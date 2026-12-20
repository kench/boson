// Tests for Twitch sign-in: request encoding, response parsing, the token
// file and the Authenticator flows, with scripted HTTP responses.

// Keep assert() active in every build type.
#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <deque>
#include <filesystem>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

#include "twitch/auth.h"
#include "twitch/authenticator.h"
#include "twitch/http.h"
#include "twitch/status.h"
#include "twitch/token-store.h"

namespace {

using boson::twitch::Authenticator;
using boson::twitch::AuthEvent;
using boson::twitch::HttpHeaders;
using boson::twitch::HttpResponse;
using boson::twitch::StoredTokens;
using boson::twitch::TokenStore;

constexpr char kClientId[] = "test-client-id";

// Example from Twitch's device code flow docs.
constexpr char kDeviceCodeBody[] = R"({
  "device_code": "ike3GM8QIdYZs43KdrWPIO36LofILoCyFEzjlQ91",
  "expires_in": 1800,
  "interval": 5,
  "user_code": "ABCDEFGH",
  "verification_uri": "https://www.twitch.tv/activate?public=true&device-code=ABCDEFGH"
})";
constexpr char kPendingBody[] =
    R"({"status": 400, "message": "authorization_pending"})";
constexpr char kTokenBody[] = R"({
  "access_token": "access-1",
  "expires_in": 14124,
  "refresh_token": "refresh-1",
  "scope": [],
  "token_type": "bearer"
})";
constexpr char kRefreshedBody[] = R"({
  "access_token": "access-2",
  "expires_in": 14124,
  "refresh_token": "refresh-2",
  "scope": [],
  "token_type": "bearer"
})";
constexpr char kValidateBody[] = R"({
  "client_id": "test-client-id",
  "login": "twitchdev",
  "scopes": ["channel:read:subscriptions"],
  "user_id": "141981764",
  "expires_in": 5520838
})";
constexpr char kInvalidTokenBody[] =
    R"({"status": 401, "message": "invalid access token"})";
constexpr char kInvalidRefreshBody[] =
    R"({"status": 400, "message": "Invalid refresh token"})";

// Plays back scripted responses in order and records every request.
class FakeHttpClient : public boson::twitch::HttpClient {
 public:
  struct Request {
    std::string method;
    std::string url;
    std::string body;
    HttpHeaders headers;
  };

  void Add(int status, std::string body) {
    responses_.push_back({status, std::move(body), status == 0 ? "down" : ""});
  }

  HttpResponse Post(const std::string& url, const std::string& body,
                    const HttpHeaders& headers) override {
    requests.push_back({"POST", url, body, headers});
    return Next();
  }
  HttpResponse Get(const std::string& url,
                   const HttpHeaders& headers) override {
    requests.push_back({"GET", url, "", headers});
    return Next();
  }

  bool done() const { return responses_.empty(); }

  std::vector<Request> requests;

 private:
  HttpResponse Next() {
    assert(!responses_.empty() && "unexpected HTTP request");
    HttpResponse response = responses_.front();
    responses_.pop_front();
    return response;
  }

  std::deque<HttpResponse> responses_;
};

// A token file in a fresh temporary folder.
class TempTokenStore {
 public:
  explicit TempTokenStore(const char* name)
      : dir_(std::filesystem::temp_directory_path() /
             (std::string("boson-test-") + name)),
        store_((std::filesystem::remove_all(dir_),
                std::filesystem::create_directories(dir_),
                dir_ / "tokens.json")) {}
  ~TempTokenStore() {
    std::error_code error;
    std::filesystem::remove_all(dir_, error);
  }
  const TokenStore& store() const { return store_; }

 private:
  std::filesystem::path dir_;
  TokenStore store_;
};

// Runs an Authenticator with no real waiting.
struct Harness {
  explicit Harness(const char* name) : tokens(name) {}

  Authenticator Make(std::string scopes = "") {
    return Authenticator(
        {kClientId, std::move(scopes)}, http, tokens.store(),
        [this](int seconds) {
          waits.push_back(seconds);
          return true;
        },
        [this](const AuthEvent& event) { events.push_back(event); });
  }

  FakeHttpClient http;
  TempTokenStore tokens;
  std::vector<int> waits;
  std::vector<AuthEvent> events;
};

void TestFormUrlEncode() {
  using boson::twitch::FormUrlEncode;
  assert(FormUrlEncode({}) == "");
  assert(FormUrlEncode({{"a", "b"}}) == "a=b");
  assert(FormUrlEncode({{"a", "b c"}, {"d", "e&f=g"}}) ==
         "a=b%20c&d=e%26f%3Dg");
  assert(FormUrlEncode({{"x", "AZaz09-._~"}}) == "x=AZaz09-._~");
  assert(FormUrlEncode({{"grant_type",
                         "urn:ietf:params:oauth:grant-type:device_code"}}) ==
         "grant_type=urn%3Aietf%3Aparams%3Aoauth%3Agrant-type%3Adevice_code");
  assert(FormUrlEncode({{"u", "\xC3\xA9"}}) == "u=%C3%A9");
}

void TestParsing() {
  using boson::twitch::ClassifyDevicePollError;
  using boson::twitch::DeviceCode;
  using boson::twitch::DevicePollResult;
  using boson::twitch::ParseDeviceCodeResponse;
  using boson::twitch::ParseErrorMessage;
  using boson::twitch::ParseTokenResponse;
  using boson::twitch::ParseValidateResponse;
  using boson::twitch::TokenInfo;
  using boson::twitch::Tokens;
  const std::optional<DeviceCode> code =
      ParseDeviceCodeResponse(kDeviceCodeBody);
  assert(code && code->user_code == "ABCDEFGH" &&
         code->device_code == "ike3GM8QIdYZs43KdrWPIO36LofILoCyFEzjlQ91" &&
         code->expires_in_seconds == 1800 && code->interval_seconds == 5);
  assert(!ParseDeviceCodeResponse(R"({"user_code": "X"})"));
  assert(!ParseDeviceCodeResponse("not json"));
  assert(!ParseDeviceCodeResponse("[]"));

  const std::optional<Tokens> tokens = ParseTokenResponse(kTokenBody);
  assert(tokens && tokens->access_token == "access-1" &&
         tokens->refresh_token == "refresh-1" &&
         tokens->expires_in_seconds == 14124);
  assert(!ParseTokenResponse(R"({"access_token": "a"})"));
  assert(!ParseTokenResponse(R"({"access_token": "", "refresh_token": "r"})"));

  const std::optional<TokenInfo> info = ParseValidateResponse(kValidateBody);
  assert(info && info->client_id == kClientId && info->login == "twitchdev" &&
         info->user_id == "141981764" && info->scopes.size() == 1 &&
         info->expires_in_seconds == 5520838);
  assert(!ParseValidateResponse(kInvalidTokenBody));

  assert(ParseErrorMessage(kPendingBody) == "authorization_pending");
  assert(!ParseErrorMessage("{}"));
  assert(ClassifyDevicePollError(400, kPendingBody) ==
         DevicePollResult::kPending);
  assert(ClassifyDevicePollError(
             400, R"({"status": 400, "message": "slow_down"})") ==
         DevicePollResult::kSlowDown);
  assert(ClassifyDevicePollError(
             400, R"({"status": 400, "message": "invalid device code"})") ==
         DevicePollResult::kFailed);
  assert(ClassifyDevicePollError(500, kPendingBody) ==
         DevicePollResult::kFailed);
}

void TestTokenStore() {
  TempTokenStore temp("store");
  const TokenStore& store = temp.store();
  assert(!store.Load());
  assert(store.Save({"access", "refresh"}));
  const std::optional<StoredTokens> loaded = store.Load();
  assert(loaded && loaded->access_token == "access" &&
         loaded->refresh_token == "refresh");
#if !defined(_WIN32)
  using std::filesystem::perms;
  const perms mode = std::filesystem::status(store.path()).permissions();
  assert((mode & (perms::group_all | perms::others_all)) == perms::none);
#endif
  assert(store.Save({"access-2", "refresh-2"}));
  assert(store.Load()->refresh_token == "refresh-2");
  assert(store.Clear());
  assert(!store.Load());
  assert(store.Clear());  // Clearing a missing file is fine.
}

void TestDeviceCodeSignIn() {
  Harness h("device");
  h.http.Add(200, kDeviceCodeBody);
  h.http.Add(400, kPendingBody);
  h.http.Add(0, "");  // Network blip while polling.
  h.http.Add(200, kTokenBody);
  h.http.Add(200, kValidateBody);
  Authenticator auth = h.Make();

  assert(auth.SignIn());
  assert(h.http.done());
  assert(auth.signed_in() && auth.access_token() == "access-1");
  assert(auth.token_info()->login == "twitchdev");

  // Requests: device code, three polls, validate.
  const auto& requests = h.http.requests;
  assert(requests.size() == 5);
  assert(requests[0].url == boson::twitch::kDeviceCodeUrl);
  assert(requests[0].body == "client_id=test-client-id&scopes=");
  assert(requests[1].url == boson::twitch::kTokenUrl);
  assert(requests[1].body.find("device_code=ike3GM8Q") != std::string::npos);
  assert(requests[4].method == "GET");
  assert(requests[4].headers.size() == 1 &&
         requests[4].headers[0].second == "OAuth access-1");
  assert((h.waits == std::vector<int>{5, 5, 5}));

  assert(h.events.size() == 2);
  assert(h.events[0].type == AuthEvent::Type::kSignInRequired);
  assert(h.events[0].user_code == "ABCDEFGH");
  assert(h.events[1].type == AuthEvent::Type::kSignedIn);
  assert(h.events[1].login == "twitchdev" &&
         h.events[1].user_id == "141981764");

  assert(h.tokens.store().Load()->refresh_token == "refresh-1");
}

void TestDeviceCodeSlowDownAndExpiry() {
  Harness h("expiry");
  h.http.Add(200, R"({"device_code": "d", "user_code": "U",
                      "verification_uri": "https://x", "expires_in": 12,
                      "interval": 5})");
  h.http.Add(400, R"({"status": 400, "message": "slow_down"})");
  Authenticator auth = h.Make();

  assert(!auth.SignIn());
  // Waited 5, was told to slow down, then 10 more is past the 12s expiry.
  assert((h.waits == std::vector<int>{5, 10}));
  assert(h.http.done());
  assert(h.events.back().type == AuthEvent::Type::kFailed);
  assert(!h.tokens.store().Load());
}

void TestDeviceCodeDenied() {
  Harness h("denied");
  h.http.Add(200, kDeviceCodeBody);
  h.http.Add(400, R"({"status": 400, "message": "invalid device code"})");
  Authenticator auth = h.Make();
  assert(!auth.SignIn());
  assert(h.events.back().type == AuthEvent::Type::kFailed);
  assert(!auth.signed_in());
}

void TestSignInWithStoredToken() {
  Harness h("stored");
  assert(h.tokens.store().Save({"old-access", "refresh-1"}));
  h.http.Add(200, kRefreshedBody);
  h.http.Add(200, kValidateBody);
  Authenticator auth = h.Make();

  assert(auth.SignIn());
  assert(h.http.done());
  assert(h.http.requests[0].body ==
         "client_id=test-client-id&grant_type=refresh_token&"
         "refresh_token=refresh-1");
  assert(auth.access_token() == "access-2");
  // The one-time refresh token was replaced right away.
  assert(h.tokens.store().Load()->refresh_token == "refresh-2");
  assert(h.events.size() == 1 &&
         h.events[0].type == AuthEvent::Type::kSignedIn);
}

void TestStoredTokenRejectedFallsBackToDeviceCode() {
  Harness h("rejected");
  assert(h.tokens.store().Save({"a", "expired-refresh"}));
  h.http.Add(400, kInvalidRefreshBody);
  h.http.Add(200, kDeviceCodeBody);
  h.http.Add(200, kTokenBody);
  h.http.Add(200, kValidateBody);
  Authenticator auth = h.Make();

  assert(auth.SignIn());
  assert(h.http.done());
  assert(h.events[0].type == AuthEvent::Type::kSignInRequired);
  assert(h.tokens.store().Load()->refresh_token == "refresh-1");
}

void TestStoredTokenNetworkErrorKeepsToken() {
  Harness h("offline");
  assert(h.tokens.store().Save({"a", "refresh-1"}));
  h.http.Add(0, "");
  Authenticator auth = h.Make();

  assert(!auth.SignIn());
  assert(h.http.done());
  assert(h.events.back().type == AuthEvent::Type::kFailed);
  assert(h.tokens.store().Load()->refresh_token == "refresh-1");
}

void TestValidateRefreshesRejectedToken() {
  Harness h("validate");
  assert(h.tokens.store().Save({"a", "refresh-1"}));
  h.http.Add(200, kTokenBody);     // Refresh at sign-in.
  h.http.Add(200, kValidateBody);  // Validate at sign-in.
  Authenticator auth = h.Make();
  assert(auth.SignIn());

  h.http.Add(401, kInvalidTokenBody);  // Hourly validation fails...
  h.http.Add(200, kRefreshedBody);     // ...so refresh...
  h.http.Add(200, kValidateBody);      // ...and validate again.
  assert(auth.Validate());
  assert(h.http.done());
  assert(auth.access_token() == "access-2");
  assert(h.tokens.store().Load()->refresh_token == "refresh-2");

  h.http.Add(0, "");  // Network error: keep the session.
  assert(auth.Validate());
  assert(auth.signed_in());
}

void TestValidateSignsOutWhenRefreshRejected() {
  Harness h("signout");
  assert(h.tokens.store().Save({"a", "refresh-1"}));
  h.http.Add(200, kTokenBody);
  h.http.Add(200, kValidateBody);
  Authenticator auth = h.Make();
  assert(auth.SignIn());

  h.http.Add(401, kInvalidTokenBody);
  h.http.Add(400, kInvalidRefreshBody);
  assert(!auth.Validate());
  assert(!auth.signed_in());
  assert(!h.tokens.store().Load());
  assert(h.events.back().type == AuthEvent::Type::kFailed);
}

void TestValidateRejectsOtherClientId() {
  Harness h("client");
  assert(h.tokens.store().Save({"a", "refresh-1"}));
  h.http.Add(200, kTokenBody);
  h.http.Add(200, R"({"client_id": "someone-else", "user_id": "1"})");
  Authenticator auth = h.Make();
  // The refreshed token belongs to another app, so SignIn() rejects it and
  // falls back to the device code flow, which this reply makes fail.
  h.http.Add(500, "");
  assert(!auth.SignIn());
  assert(!auth.signed_in());
}

void TestMissingScopes() {
  using boson::twitch::MissingScopes;
  assert(MissingScopes("", {}).empty());
  assert(MissingScopes("a b", {"b", "a", "c"}).empty());
  assert(
      (MissingScopes("a  b c", {"b"}) == std::vector<std::string>{"a", "c"}));
}

void TestStoredTokenMissingScopesAsksAgain() {
  Harness h("scopes");
  assert(h.tokens.store().Save({"a", "refresh-1"}));
  h.http.Add(200, kTokenBody);     // Refresh works...
  h.http.Add(200, kValidateBody);  // ...but only has channel:read:subs.
  h.http.Add(200, kDeviceCodeBody);
  h.http.Add(200, kRefreshedBody);
  h.http.Add(200, kValidateBody);
  Authenticator auth = h.Make("bits:read channel:read:subscriptions");

  assert(auth.SignIn());
  assert(h.http.done());
  assert(h.http.requests[2].url == boson::twitch::kDeviceCodeUrl);
  assert(h.http.requests[2].body.find("scopes=bits%3Aread%20channel") !=
         std::string::npos);
  assert(h.events[0].type == AuthEvent::Type::kFailed);
  assert(h.events[0].message ==
         "Boson needs more Twitch permissions; sign in again");
  assert(h.events[1].type == AuthEvent::Type::kSignInRequired);
  assert(h.events.back().type == AuthEvent::Type::kSignedIn);
  assert(h.tokens.store().Load()->refresh_token == "refresh-2");
}

void TestStatusText() {
  using boson::twitch::DescribeAuthEvent;
  using boson::twitch::ShortUrl;
  assert(ShortUrl("https://www.twitch.tv/activate?device-code=ABC") ==
         "twitch.tv/activate");
  assert(ShortUrl("https://id.twitch.tv/") == "id.twitch.tv");
  assert(ShortUrl("twitch.tv/activate#x") == "twitch.tv/activate");

  AuthEvent event;
  event.type = AuthEvent::Type::kSignInRequired;
  event.verification_uri =
      "https://www.twitch.tv/activate?public=true&device-code=ABCDEFGH";
  event.user_code = "ABCDEFGH";
  assert(DescribeAuthEvent(event) ==
         "Sign in to Twitch: go to twitch.tv/activate and enter code ABCDEFGH");
  event.type = AuthEvent::Type::kSignedIn;
  event.login = "kenley";
  assert(DescribeAuthEvent(event) == "Signed in to Twitch as kenley");
  event.type = AuthEvent::Type::kFailed;
  event.message = "The Twitch sign-in code expired";
  assert(DescribeAuthEvent(event) == "Twitch: The Twitch sign-in code expired");
}

}  // namespace

int main() {
  TestFormUrlEncode();
  TestParsing();
  TestTokenStore();
  TestDeviceCodeSignIn();
  TestDeviceCodeSlowDownAndExpiry();
  TestDeviceCodeDenied();
  TestSignInWithStoredToken();
  TestStoredTokenRejectedFallsBackToDeviceCode();
  TestStoredTokenNetworkErrorKeepsToken();
  TestValidateRefreshesRejectedToken();
  TestValidateSignsOutWhenRefreshRejected();
  TestValidateRejectsOtherClientId();
  TestStatusText();
  TestMissingScopes();
  TestStoredTokenMissingScopesAsksAgain();
  std::puts("twitch-auth: all tests passed");
  return 0;
}
