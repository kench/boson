#include "theme.h"

#include <array>
#include <cmath>
#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>
#include <utility>

namespace {

using json = nlohmann::json;

// The layout fields a theme can set, by their name in theme.json.
struct LayoutField {
  const char* name;
  float OverlayLayout::* member;
  bool is_font_size;  // Must be above zero.
};

constexpr std::array<LayoutField, 13> kLayoutFields = {{
    {"card_width", &OverlayLayout::card_width, false},
    {"card_top", &OverlayLayout::card_top, false},
    {"card_padding", &OverlayLayout::card_padding, false},
    {"card_accent_width", &OverlayLayout::card_accent_width, false},
    {"title_message_gap", &OverlayLayout::title_message_gap, false},
    {"title_size", &OverlayLayout::title_size, true},
    {"message_size", &OverlayLayout::message_size, true},
    {"status_bar_height", &OverlayLayout::status_bar_height, false},
    {"status_left", &OverlayLayout::status_left, false},
    {"status_top", &OverlayLayout::status_top, false},
    {"detail_top", &OverlayLayout::detail_top, false},
    {"status_size", &OverlayLayout::status_size, true},
    {"detail_size", &OverlayLayout::detail_size, true},
}};

// Larger than any canvas, so a typo like 9600 for 960 is caught.
constexpr float kMaxLayoutValue = 4000;

struct ColorField {
  const char* name;
  ThemeColor Theme::* member;
};

constexpr std::array<ColorField, 7> kColorFields = {{
    {"card", &Theme::card_color},
    {"accent", &Theme::accent_color},
    {"title", &Theme::title_color},
    {"message", &Theme::message_color},
    {"status_bar", &Theme::status_bar_color},
    {"status", &Theme::status_color},
    {"detail", &Theme::detail_color},
}};

struct FontField {
  const char* name;
  ThemeFont Theme::* member;
};

constexpr std::array<FontField, 4> kFontFields = {{
    {"title", &Theme::title_font},
    {"message", &Theme::message_font},
    {"status", &Theme::status_font},
    {"detail", &Theme::detail_font},
}};

int HexDigit(char c) {
  if (c >= '0' && c <= '9') {
    return c - '0';
  }
  if (c >= 'a' && c <= 'f') {
    return c - 'a' + 10;
  }
  if (c >= 'A' && c <= 'F') {
    return c - 'A' + 10;
  }
  return -1;
}

// Parses "#RRGGBB" or "#RRGGBBAA".
std::optional<ThemeColor> ParseColor(std::string_view text) {
  if ((text.size() != 7 && text.size() != 9) || text[0] != '#') {
    return std::nullopt;
  }
  std::array<std::uint8_t, 4> channels = {0, 0, 0, 255};
  for (std::size_t i = 1; i < text.size(); i += 2) {
    const int high = HexDigit(text[i]);
    const int low = HexDigit(text[i + 1]);
    if (high < 0 || low < 0) {
      return std::nullopt;
    }
    channels[(i - 1) / 2] = static_cast<std::uint8_t>(high * 16 + low);
  }
  return ThemeColor{channels[0], channels[1], channels[2], channels[3]};
}

// Whether `path` stays inside the folder it's relative to: not absolute,
// and no "..".
bool IsInsideFolder(const std::filesystem::path& path) {
  if (path.empty() || path.is_absolute() || path.has_root_name() ||
      path.has_root_directory()) {
    return false;
  }
  for (const std::filesystem::path& part : path) {
    if (part == "..") {
      return false;
    }
  }
  return true;
}

class Parser {
 public:
  explicit Parser(std::filesystem::path folder) : folder_(std::move(folder)) {}

  ThemeParse Parse(std::string_view text) {
    const json data = json::parse(text, /*cb=*/nullptr,
                                  /*allow_exceptions=*/false);
    if (!data.is_object()) {
      result_.error = "theme.json isn't a JSON object";
      return std::move(result_);
    }
    Theme theme;
    for (const auto& [key, value] : data.items()) {
      if (key == "name") {
        if (value.is_string() && !value.get<std::string>().empty()) {
          theme.name = value.get<std::string>();
        } else {
          Warn("\"name\" should be a non-empty string");
        }
      } else if (key == "colors") {
        ReadColors(value, theme);
      } else if (key == "fonts") {
        ReadFonts(value, theme);
      } else if (key == "landscape") {
        ReadLayout(key, value, theme.landscape);
      } else if (key == "portrait") {
        ReadLayout(key, value, theme.portrait);
      } else {
        Warn("unknown field \"" + key + "\"");
      }
    }
    result_.theme = std::move(theme);
    return std::move(result_);
  }

 private:
  void Warn(std::string text) { result_.warnings.push_back(std::move(text)); }

  // Whether `value` is an object; warns if not.
  bool CheckObject(const std::string& key, const json& value) {
    if (!value.is_object()) {
      Warn("\"" + key + "\" should be an object");
      return false;
    }
    return true;
  }

  void ReadColors(const json& colors, Theme& theme) {
    if (!CheckObject("colors", colors)) {
      return;
    }
    for (const auto& [key, value] : colors.items()) {
      const ColorField* field = nullptr;
      for (const ColorField& candidate : kColorFields) {
        if (key == candidate.name) {
          field = &candidate;
        }
      }
      if (field == nullptr) {
        Warn("unknown colour \"colors." + key + "\"");
        continue;
      }
      std::optional<ThemeColor> color;
      if (value.is_string()) {
        color = ParseColor(value.get<std::string>());
      }
      if (!color) {
        Warn("\"colors." + key + R"(" should be "#RRGGBB" or "#RRGGBBAA")");
        continue;
      }
      theme.*(field->member) = *color;
    }
  }

  void ReadFonts(const json& fonts, Theme& theme) {
    if (!CheckObject("fonts", fonts)) {
      return;
    }
    for (const auto& [key, value] : fonts.items()) {
      const FontField* field = nullptr;
      for (const FontField& candidate : kFontFields) {
        if (key == candidate.name) {
          field = &candidate;
        }
      }
      if (field == nullptr) {
        Warn("unknown font \"fonts." + key + "\"");
        continue;
      }
      if (!value.is_string()) {
        Warn("\"fonts." + key + "\" should be a file name");
        continue;
      }
      const std::filesystem::path relative =
          std::filesystem::path(value.get<std::string>()).lexically_normal();
      if (!IsInsideFolder(relative)) {
        Warn("\"fonts." + key + "\" must be a file inside the theme's folder");
        continue;
      }
      theme.*(field->member) = {folder_ / relative, /*bundled=*/false};
    }
  }

  void ReadLayout(const std::string& name, const json& values,
                  OverlayLayout& layout) {
    if (!CheckObject(name, values)) {
      return;
    }
    for (const auto& [key, value] : values.items()) {
      const LayoutField* field = nullptr;
      for (const LayoutField& candidate : kLayoutFields) {
        if (key == candidate.name) {
          field = &candidate;
        }
      }
      std::string full_name = name;
      full_name += '.';
      full_name += key;
      if (field == nullptr) {
        Warn("unknown field \"" + full_name + "\"");
        continue;
      }
      if (!value.is_number()) {
        Warn("\"" + full_name + "\" should be a number");
        continue;
      }
      const auto number = value.get<float>();
      if (!std::isfinite(number) || number < 0 || number > kMaxLayoutValue ||
          (field->is_font_size && number == 0)) {
        Warn("\"" + full_name + "\" is out of range");
        continue;
      }
      layout.*(field->member) = number;
    }
  }

  std::filesystem::path folder_;
  ThemeParse result_;
};

}  // namespace

ThemeParse ParseTheme(std::string_view text,
                      const std::filesystem::path& folder) {
  return Parser(folder).Parse(text);
}

ThemeParse LoadTheme(const std::filesystem::path& folder) {
  const std::filesystem::path path = folder / kThemeFile;
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    ThemeParse result;
    result.error = "couldn't read " + path.string();
    return result;
  }
  const std::string contents((std::istreambuf_iterator<char>(in)),
                             std::istreambuf_iterator<char>());
  return ParseTheme(contents, folder);
}

std::optional<std::filesystem::path> InstalledThemeFolder(
    const std::filesystem::path& pref_path, std::string_view name) {
  if (name.empty() || name == "." || name == ".." ||
      name.find_first_of("/\\:") != std::string_view::npos) {
    return std::nullopt;
  }
  return pref_path / kThemesFolder / std::filesystem::path(name);
}
