#ifndef BOSON_SRC_TWITCH_AUTHENTICATOR_H_
#define BOSON_SRC_TWITCH_AUTHENTICATOR_H_

#include <functional>
#include <optional>
#include <string>

#include "twitch/auth.h"
#include "twitch/http.h"
#include "twitch/token-store.h"

namespace boson::twitch {

// Something the user should hear about. Never contains tokens.
struct AuthEvent {
  enum class Type {
    // Open `verification_uri` and confirm `user_code` to sign in.
    kSignInRequired,
    // Signed in as `login` (`user_id`).
    kSignedIn,
    // Sign-in failed or was lost; `message` says why. A retry may follow.
    kFailed,
  };
  Type type = Type::kFailed;
  std::string user_code;
  std::string verification_uri;
  std::string login;
  std::string user_id;
  std::string message;
};

// Gets and keeps a Twitch user access token with the device code flow, a
// stored refresh token, and the hourly validation Twitch requires. Blocking:
// run it on a background thread.
class Authenticator {
 public:
  struct Options {
    std::string client_id;
    // Space-separated OAuth scopes; may be empty.
    std::string scopes;
  };
  // Waits `seconds`; returns false if the app is shutting down.
  using WaitFunction = std::function<bool(int seconds)>;
  using EventFunction = std::function<void(const AuthEvent&)>;

  Authenticator(Options options, HttpClient& http, const TokenStore& store,
                WaitFunction wait, EventFunction on_event);

  // Signs in with the stored refresh token if there is one, otherwise with
  // the device code flow. Returns true once signed in and validated.
  bool SignIn();

  // Validates the current token (Twitch requires this hourly), refreshing it
  // if Twitch rejects it. Returns false if the session is gone and SignIn()
  // is needed again. A network failure keeps the session.
  bool Validate();

  bool signed_in() const { return token_info_.has_value(); }
  // Only valid while signed_in().
  const std::string& access_token() const { return tokens_.access_token; }
  const std::optional<TokenInfo>& token_info() const { return token_info_; }

 private:
  enum class RefreshResult { kRefreshed, kRejected, kNetworkError };
  enum class ValidateResult { kValid, kRejected, kNetworkError };

  bool SignInWithDeviceCode();
  RefreshResult Refresh();
  ValidateResult ValidateOnce();
  void SaveTokens();
  void SignOut(const std::string& message);
  void Report(AuthEvent::Type type, const std::string& message = {});

  Options options_;
  HttpClient& http_;
  const TokenStore& store_;
  WaitFunction wait_;
  EventFunction on_event_;

  StoredTokens tokens_;
  std::optional<TokenInfo> token_info_;
};

}  // namespace boson::twitch

#endif  // BOSON_SRC_TWITCH_AUTHENTICATOR_H_
