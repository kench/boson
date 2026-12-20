#ifndef BOSON_SRC_OPTIONS_H_
#define BOSON_SRC_OPTIONS_H_

#include <cstdint>

// Name of the environment variable that makes Boson quit after a number of
// frames. Used by tests and CI so the app exits on its own.
inline constexpr char kQuitAfterFramesEnv[] = "BOSON_QUIT_AFTER_FRAMES";

// With a frame limit, the app saves its last frame as a BMP image at the path
// in this environment variable. CI uses it to check what's drawn.
inline constexpr char kScreenshotEnv[] = "BOSON_SCREENSHOT";

// When set (to anything), the app shows a test alert at startup. CI uses it
// so the screenshot includes an alert.
inline constexpr char kTestAlertEnv[] = "BOSON_TEST_ALERT";

// When set (to anything), the app also draws the vertical (9:16) overlay,
// as if Settings::vertical were on. CI uses it.
inline constexpr char kVerticalEnv[] = "BOSON_VERTICAL";

// With a frame limit and kVerticalEnv, the app saves the last vertical frame
// as a BMP image at this path (transparent around the alert).
inline constexpr char kVerticalScreenshotEnv[] = "BOSON_VERTICAL_SCREENSHOT";

// A theme's folder, used instead of the theme the settings name. For theme
// authors trying a theme out, and CI.
inline constexpr char kThemeEnv[] = "BOSON_THEME";

// When set (to anything), the app doesn't sign in to Twitch, even if it was
// built with a client ID. CI's runs of the app use it, so they never start a
// sign-in or open a browser.
inline constexpr char kNoTwitchEnv[] = "BOSON_NO_TWITCH";

// Parses a frame limit. Returns 0 (no limit) unless `value` is a non-empty
// string of decimal digits that fits in 64 bits.
std::uint64_t ParseFrameLimit(const char* value);

#endif  // BOSON_SRC_OPTIONS_H_
