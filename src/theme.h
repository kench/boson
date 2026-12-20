#ifndef BOSON_SRC_THEME_H_
#define BOSON_SRC_THEME_H_

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "overlay-layout.h"

// The theme the app uses unless the settings name another: the look built
// into the app.
inline constexpr char kDefaultThemeName[] = "default";
// The file in a theme's folder that describes it.
inline constexpr char kThemeFile[] = "theme.json";
// The folder, in the per-user folder from SDL_GetPrefPath(), that holds
// installed themes, one folder each: themes/<name>/theme.json.
inline constexpr char kThemesFolder[] = "themes";

struct ThemeColor {
  std::uint8_t r = 0;
  std::uint8_t g = 0;
  std::uint8_t b = 0;
  std::uint8_t a = 255;

  bool operator==(const ThemeColor&) const = default;
};

// A font file: one bundled with the app (a path under its resources, see
// FindResource()), or one in a theme's folder (a full path).
struct ThemeFont {
  std::filesystem::path path;
  bool bundled = true;

  bool operator==(const ThemeFont&) const = default;
};

// A PNG in a theme's folder, drawn as a 9-slice: stretched to fill a
// rectangle, except that its corners keep their size and its edges stretch
// only along their length. The slice insets say how far in from each edge,
// in the image's pixels, the corners and edges end; zero everywhere
// stretches the whole image.
struct ThemeImage {
  std::filesystem::path path;  // A full path.
  float left = 0;
  float right = 0;
  float top = 0;
  float bottom = 0;
  // Canvas units per image pixel for the corners and edges: 0.5 for an
  // image drawn at twice the canvas's resolution.
  float scale = 1;

  bool operator==(const ThemeImage&) const = default;
};

// Limits on a theme's images, checked before and after loading one.
inline constexpr int kMaxThemeImageMebibytes = 16;
inline constexpr std::uintmax_t kMaxThemeImageBytes =
    std::uintmax_t{kMaxThemeImageMebibytes} * 1024 * 1024;
inline constexpr int kMaxThemeImageSide = 4096;

// How the overlay looks. The defaults are the look built into the app.
struct Theme {
  std::string name = "Default";

  ThemeColor card_color = {24, 24, 32, 255};
  ThemeColor accent_color = {145, 70, 255, 255};  // The stripe on the card.
  ThemeColor title_color = {255, 255, 255, 255};
  ThemeColor message_color = {220, 220, 230, 255};
  ThemeColor status_bar_color = {0, 0, 0, 160};
  ThemeColor status_color = {255, 255, 255, 255};
  ThemeColor detail_color = {210, 210, 210, 255};

  // Images drawn instead of the card (with its accent stripe) and the status
  // bar's colours. If one can't be loaded, its colours are drawn.
  std::optional<ThemeImage> card_image;
  std::optional<ThemeImage> status_bar_image;

  ThemeFont title_font = {"fonts/source-sans/SourceSans3-Semibold.ttf"};
  ThemeFont message_font = {"fonts/source-sans/SourceSans3-Regular.ttf"};
  ThemeFont status_font = {"fonts/source-sans/SourceSans3-Semibold.ttf"};
  ThemeFont detail_font = {"fonts/source-sans/SourceSans3-Regular.ttf"};

  // Sizes and positions, on each overlay's design canvas (whose size a
  // theme can't change).
  OverlayLayout landscape = kLandscapeLayout;
  OverlayLayout portrait = kPortraitLayout;
};

// The result of reading a theme. Problems with single fields are warnings:
// those fields keep their defaults and the rest of the theme applies.
struct ThemeParse {
  std::optional<Theme> theme;  // Nothing if the theme can't be used at all.
  std::string error;           // Why, when there's no theme.
  std::vector<std::string> warnings;
};

// Parses a theme.json's contents. `folder` is the theme's folder, which
// font paths are relative to. Fails only if `text` isn't a JSON object.
ThemeParse ParseTheme(std::string_view text,
                      const std::filesystem::path& folder);

// Why an image `width` by `height` pixels can't be drawn as `image`, or
// nothing if it can: too large, or slices that leave no middle.
std::optional<std::string> ThemeImageProblem(const ThemeImage& image, int width,
                                             int height);

// Reads `folder`/theme.json.
ThemeParse LoadTheme(const std::filesystem::path& folder);

// The folder of the installed theme `name` under `pref_path`, or nothing if
// `name` isn't a plain folder name (empty, "." or "..", or with a slash
// or colon).
std::optional<std::filesystem::path> InstalledThemeFolder(
    const std::filesystem::path& pref_path, std::string_view name);

#endif  // BOSON_SRC_THEME_H_
