#include "twitch/auth.h"

#include <algorithm>
#include <nlohmann/json.hpp>

namespace boson::twitch {
namespace {

using nlohmann::json;

json ParseJson(std::string_view body) {
  return json::parse(body.begin(), body.end(), /*cb=*/nullptr,
                     /*allow_exceptions=*/false);
}

bool GetString(const json& object, const char* key, std::string* out) {
  const auto it = object.find(key);
  if (it == object.end() || !it->is_string()) {
    return false;
  }
  *out = it->get<std::string>();
  return true;
}

bool GetInt(const json& object, const char* key, int* out) {
  const auto it = object.find(key);
  if (it == object.end() || !it->is_number_integer()) {
    return false;
  }
  *out = it->get<int>();
  return true;
}

bool IsUnreserved(unsigned char c) {
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
         (c >= '0' && c <= '9') || c == '-' || c == '.' || c == '_' || c == '~';
}

void AppendEncoded(std::string_view value, std::string* out) {
  constexpr char kHex[] = "0123456789ABCDEF";
  for (const char ch : value) {
    // Held as unsigned int so the shifts and masks below stay unsigned.
    const unsigned int c = static_cast<unsigned char>(ch);
    if (IsUnreserved(c)) {
      out->push_back(ch);
    } else {
      out->push_back('%');
      out->push_back(kHex[c >> 4]);
      out->push_back(kHex[c & 0x0F]);
    }
  }
}

}  // namespace

std::string FormUrlEncode(const FormFields& fields) {
  std::string out;
  for (const auto& [key, value] : fields) {
    if (!out.empty()) {
      out.push_back('&');
    }
    AppendEncoded(key, &out);
    out.push_back('=');
    AppendEncoded(value, &out);
  }
  return out;
}

FormFields DeviceCodeRequest(std::string_view client_id,
                             std::string_view scopes) {
  return {{"client_id", std::string(client_id)},
          {"scopes", std::string(scopes)}};
}

FormFields DeviceTokenRequest(std::string_view client_id,
                              std::string_view scopes,
                              std::string_view device_code) {
  return {{"client_id", std::string(client_id)},
          {"scopes", std::string(scopes)},
          {"device_code", std::string(device_code)},
          {"grant_type", "urn:ietf:params:oauth:grant-type:device_code"}};
}

FormFields RefreshTokenRequest(std::string_view client_id,
                               std::string_view refresh_token) {
  return {{"client_id", std::string(client_id)},
          {"grant_type", "refresh_token"},
          {"refresh_token", std::string(refresh_token)}};
}

std::optional<DeviceCode> ParseDeviceCodeResponse(std::string_view body) {
  const json data = ParseJson(body);
  if (!data.is_object()) {
    return std::nullopt;
  }
  DeviceCode code;
  if (!GetString(data, "device_code", &code.device_code) ||
      !GetString(data, "user_code", &code.user_code) ||
      !GetString(data, "verification_uri", &code.verification_uri) ||
      !GetInt(data, "expires_in", &code.expires_in_seconds) ||
      !GetInt(data, "interval", &code.interval_seconds)) {
    return std::nullopt;
  }
  return code;
}

std::optional<Tokens> ParseTokenResponse(std::string_view body) {
  const json data = ParseJson(body);
  if (!data.is_object()) {
    return std::nullopt;
  }
  Tokens tokens;
  if (!GetString(data, "access_token", &tokens.access_token) ||
      !GetString(data, "refresh_token", &tokens.refresh_token) ||
      tokens.access_token.empty() || tokens.refresh_token.empty()) {
    return std::nullopt;
  }
  GetInt(data, "expires_in", &tokens.expires_in_seconds);
  return tokens;
}

std::optional<std::string> ParseErrorMessage(std::string_view body) {
  const json data = ParseJson(body);
  std::string message;
  if (!data.is_object() || !GetString(data, "message", &message)) {
    return std::nullopt;
  }
  return message;
}

DevicePollResult ClassifyDevicePollError(int status, std::string_view body) {
  if (status != 400) {
    return DevicePollResult::kFailed;
  }
  const std::optional<std::string> message = ParseErrorMessage(body);
  if (message == "authorization_pending") {
    return DevicePollResult::kPending;
  }
  // Not in Twitch's docs, but part of the device code standard (RFC 8628).
  if (message == "slow_down") {
    return DevicePollResult::kSlowDown;
  }
  return DevicePollResult::kFailed;
}

std::optional<TokenInfo> ParseValidateResponse(std::string_view body) {
  const json data = ParseJson(body);
  if (!data.is_object()) {
    return std::nullopt;
  }
  TokenInfo info;
  if (!GetString(data, "client_id", &info.client_id) ||
      !GetString(data, "user_id", &info.user_id)) {
    return std::nullopt;
  }
  GetString(data, "login", &info.login);
  GetInt(data, "expires_in", &info.expires_in_seconds);
  const auto scopes = data.find("scopes");
  if (scopes != data.end() && scopes->is_array()) {
    for (const json& scope : *scopes) {
      if (scope.is_string()) {
        info.scopes.push_back(scope.get<std::string>());
      }
    }
  }
  return info;
}

std::vector<std::string> MissingScopes(
    std::string_view required, const std::vector<std::string>& granted) {
  std::vector<std::string> missing;
  while (!required.empty()) {
    const std::size_t space = required.find(' ');
    const std::string_view scope = required.substr(0, space);
    required.remove_prefix(space == std::string_view::npos ? required.size()
                                                           : space + 1);
    if (!scope.empty() && std::ranges::find(granted, scope) == granted.end()) {
      missing.emplace_back(scope);
    }
  }
  return missing;
}

}  // namespace boson::twitch
