#ifndef BOSON_SRC_TWITCH_STATUS_H_
#define BOSON_SRC_TWITCH_STATUS_H_

#include <string>
#include <string_view>

#include "twitch/authenticator.h"

namespace boson::twitch {

// One line for the screen and log describing a sign-in event.
std::string DescribeAuthEvent(const AuthEvent& event);

// A URL as a person would type it: no scheme, "www." or query, e.g.
// "https://www.twitch.tv/activate?device-code=X" -> "twitch.tv/activate".
std::string ShortUrl(std::string_view url);

}  // namespace boson::twitch

#endif  // BOSON_SRC_TWITCH_STATUS_H_
