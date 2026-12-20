#include "twitch/authenticator.h"

#include <algorithm>
#include <utility>

namespace boson::twitch {
namespace {

// Used when Twitch's device code response has no usable polling interval.
constexpr int kDefaultPollSeconds = 5;
// Added to the interval when Twitch asks to slow down (RFC 8628).
constexpr int kSlowDownSeconds = 5;

std::string Describe(const HttpResponse& response) {
  if (response.status == 0) {
    return "network error: " + response.error;
  }
  const std::optional<std::string> message = ParseErrorMessage(response.body);
  return "HTTP " + std::to_string(response.status) +
         (message ? ": " + *message : "");
}

}  // namespace

Authenticator::Authenticator(Options options, HttpClient& http,
                             const TokenStore& store, WaitFunction wait,
                             EventFunction on_event)
    : options_(std::move(options)),
      http_(http),
      store_(store),
      wait_(std::move(wait)),
      on_event_(std::move(on_event)) {}

bool Authenticator::SignIn() {
  token_info_.reset();
  if (std::optional<StoredTokens> stored = store_.Load()) {
    tokens_ = *std::move(stored);
    switch (Refresh()) {
      case RefreshResult::kRefreshed:
        if (ValidateOnce() != ValidateResult::kValid) {
          break;
        }
        if (token_info_ &&
            MissingScopes(options_.scopes, token_info_->scopes).empty()) {
          Report(AuthEvent::Type::kSignedIn);
          return true;
        }
        // Signed in before Boson needed these permissions; ask again.
        SignOut("Boson needs more Twitch permissions; sign in again");
        break;
      case RefreshResult::kRejected:
        // Expired (30 days for public clients), revoked or already used.
        store_.Clear();
        break;
      case RefreshResult::kNetworkError:
        // Keep the stored token and let the caller retry later.
        Report(AuthEvent::Type::kFailed, "Couldn't reach Twitch to sign in");
        return false;
    }
  }
  return SignInWithDeviceCode();
}

bool Authenticator::Validate() {
  switch (ValidateOnce()) {
    case ValidateResult::kValid:
    case ValidateResult::kNetworkError:
      return true;
    case ValidateResult::kRejected:
      break;
  }
  switch (Refresh()) {
    case RefreshResult::kRefreshed:
      if (ValidateOnce() != ValidateResult::kRejected) {
        return true;
      }
      break;
    case RefreshResult::kNetworkError:
      // The access token is rejected but the refresh token may still work.
      return true;
    case RefreshResult::kRejected:
      break;
  }
  SignOut("Twitch ended the session; sign in again");
  return false;
}

bool Authenticator::SignInWithDeviceCode() {
  const HttpResponse start = http_.PostForm(
      kDeviceCodeUrl,
      FormUrlEncode(DeviceCodeRequest(options_.client_id, options_.scopes)));
  if (start.status != 200) {
    Report(AuthEvent::Type::kFailed,
           "Couldn't start Twitch sign-in (" + Describe(start) + ")");
    return false;
  }
  const std::optional<DeviceCode> code = ParseDeviceCodeResponse(start.body);
  if (!code) {
    Report(AuthEvent::Type::kFailed, "Unexpected reply from Twitch sign-in");
    return false;
  }

  AuthEvent prompt;
  prompt.type = AuthEvent::Type::kSignInRequired;
  prompt.user_code = code->user_code;
  prompt.verification_uri = code->verification_uri;
  on_event_(prompt);

  const std::string poll_body = FormUrlEncode(DeviceTokenRequest(
      options_.client_id, options_.scopes, code->device_code));
  int interval =
      code->interval_seconds > 0 ? code->interval_seconds : kDefaultPollSeconds;
  int waited = 0;
  while (true) {
    if (!wait_(interval)) {
      return false;
    }
    waited += interval;
    if (waited > code->expires_in_seconds) {
      Report(AuthEvent::Type::kFailed, "The Twitch sign-in code expired");
      return false;
    }

    const HttpResponse poll = http_.PostForm(kTokenUrl, poll_body);
    if (poll.status == 200) {
      const std::optional<Tokens> tokens = ParseTokenResponse(poll.body);
      if (!tokens) {
        Report(AuthEvent::Type::kFailed, "Unexpected token reply from Twitch");
        return false;
      }
      tokens_ = {tokens->access_token, tokens->refresh_token};
      SaveTokens();
      if (ValidateOnce() != ValidateResult::kValid) {
        Report(AuthEvent::Type::kFailed, "Twitch rejected the new token");
        return false;
      }
      Report(AuthEvent::Type::kSignedIn);
      return true;
    }
    if (poll.status == 0) {
      continue;  // Network blip; keep polling until the code expires.
    }
    switch (ClassifyDevicePollError(poll.status, poll.body)) {
      case DevicePollResult::kPending:
        break;
      case DevicePollResult::kSlowDown:
        interval += kSlowDownSeconds;
        break;
      case DevicePollResult::kFailed:
        Report(AuthEvent::Type::kFailed,
               "Twitch sign-in failed (" + Describe(poll) + ")");
        return false;
    }
  }
}

Authenticator::RefreshResult Authenticator::Refresh() {
  const HttpResponse response = http_.PostForm(
      kTokenUrl, FormUrlEncode(RefreshTokenRequest(options_.client_id,
                                                   tokens_.refresh_token)));
  if (response.status == 0) {
    return RefreshResult::kNetworkError;
  }
  const std::optional<Tokens> tokens =
      response.status == 200 ? ParseTokenResponse(response.body) : std::nullopt;
  if (!tokens) {
    return RefreshResult::kRejected;
  }
  // Public clients' refresh tokens work once, so save the new one now.
  tokens_ = {tokens->access_token, tokens->refresh_token};
  SaveTokens();
  return RefreshResult::kRefreshed;
}

Authenticator::ValidateResult Authenticator::ValidateOnce() {
  const HttpResponse response = http_.Get(
      kValidateUrl, {{"Authorization", "OAuth " + tokens_.access_token}});
  if (response.status == 0) {
    return ValidateResult::kNetworkError;
  }
  if (response.status != 200) {
    return ValidateResult::kRejected;
  }
  std::optional<TokenInfo> info = ParseValidateResponse(response.body);
  if (!info || info->client_id != options_.client_id) {
    return ValidateResult::kRejected;
  }
  token_info_ = std::move(info);
  return ValidateResult::kValid;
}

void Authenticator::SaveTokens() {
  if (!store_.Save(tokens_)) {
    Report(AuthEvent::Type::kFailed,
           "Couldn't save the Twitch sign-in; you'll be asked again next time");
  }
}

void Authenticator::SignOut(const std::string& message) {
  token_info_.reset();
  tokens_ = {};
  store_.Clear();
  Report(AuthEvent::Type::kFailed, message);
}

void Authenticator::Report(AuthEvent::Type type, const std::string& message) {
  AuthEvent event;
  event.type = type;
  event.message = message;
  if (token_info_) {
    event.login = token_info_->login;
    event.user_id = token_info_->user_id;
  }
  on_event_(event);
}

}  // namespace boson::twitch
