#include "twitch/status.h"

namespace boson::twitch {

std::string DescribeAuthEvent(const AuthEvent& event) {
  switch (event.type) {
    case AuthEvent::Type::kSignInRequired:
      return "Sign in to Twitch: go to " + ShortUrl(event.verification_uri) +
             " and enter code " + event.user_code;
    case AuthEvent::Type::kSignedIn:
      return "Signed in to Twitch as " + event.login;
    case AuthEvent::Type::kFailed:
      break;
  }
  return "Twitch: " + event.message;
}

std::string ShortUrl(std::string_view url) {
  if (const std::size_t scheme = url.find("://");
      scheme != std::string_view::npos) {
    url.remove_prefix(scheme + 3);
  }
  if (url.starts_with("www.")) {
    url.remove_prefix(4);
  }
  if (const std::size_t end = url.find_first_of("?#");
      end != std::string_view::npos) {
    url = url.substr(0, end);
  }
  if (url.ends_with('/')) {
    url.remove_suffix(1);
  }
  return std::string(url);
}

}  // namespace boson::twitch
