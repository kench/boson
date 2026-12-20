#ifndef BOSON_SRC_TWITCH_AUTH_H_
#define BOSON_SRC_TWITCH_AUTH_H_

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Requests and responses for Twitch's OAuth device code flow, token refresh
// and token validation. See
// https://dev.twitch.tv/docs/authentication/getting-tokens-oauth/#device-code-grant-flow
namespace boson::twitch {

inline constexpr char kDeviceCodeUrl[] = "https://id.twitch.tv/oauth2/device";
inline constexpr char kTokenUrl[] = "https://id.twitch.tv/oauth2/token";
inline constexpr char kValidateUrl[] = "https://id.twitch.tv/oauth2/validate";

using FormFields = std::vector<std::pair<std::string, std::string>>;

// Encodes `fields` as application/x-www-form-urlencoded. Every byte other
// than A-Z, a-z, 0-9 and "-._~" is percent-encoded.
std::string FormUrlEncode(const FormFields& fields);

// Form bodies for the three token requests.
FormFields DeviceCodeRequest(std::string_view client_id,
                             std::string_view scopes);
FormFields DeviceTokenRequest(std::string_view client_id,
                              std::string_view scopes,
                              std::string_view device_code);
FormFields RefreshTokenRequest(std::string_view client_id,
                               std::string_view refresh_token);

// Response of POST /oauth2/device.
struct DeviceCode {
  std::string device_code;
  std::string user_code;
  std::string verification_uri;
  int expires_in_seconds = 0;
  int interval_seconds = 0;
};
std::optional<DeviceCode> ParseDeviceCodeResponse(std::string_view body);

// Successful response of POST /oauth2/token (device code or refresh).
struct Tokens {
  std::string access_token;
  std::string refresh_token;
  int expires_in_seconds = 0;
};
std::optional<Tokens> ParseTokenResponse(std::string_view body);

// Twitch reports OAuth errors as {"status": 400, "message": "..."}.
// Returns the message, if the body has one.
std::optional<std::string> ParseErrorMessage(std::string_view body);

// What to do after a non-200 answer while polling for the device token.
enum class DevicePollResult {
  kPending,   // The user hasn't approved yet; poll again.
  kSlowDown,  // Poll again, less often.
  kFailed,    // Expired, denied or invalid; start over.
};
DevicePollResult ClassifyDevicePollError(int status, std::string_view body);

// Successful response of GET /oauth2/validate.
struct TokenInfo {
  std::string client_id;
  std::string login;
  std::string user_id;
  std::vector<std::string> scopes;
  int expires_in_seconds = 0;
};
std::optional<TokenInfo> ParseValidateResponse(std::string_view body);

// The scopes in space-separated `required` that `granted` lacks.
std::vector<std::string> MissingScopes(std::string_view required,
                                       const std::vector<std::string>& granted);

}  // namespace boson::twitch

#endif  // BOSON_SRC_TWITCH_AUTH_H_
