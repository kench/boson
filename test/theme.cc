// Keep assert() active in every build type.
#undef NDEBUG
#include "theme.h"

#include <cassert>
#include <filesystem>
#include <string>

namespace {

const std::filesystem::path kFolder = "themes/night";

bool HasWarning(const ThemeParse& parse, const std::string& part) {
  for (const std::string& warning : parse.warnings) {
    if (warning.find(part) != std::string::npos) {
      return true;
    }
  }
  return false;
}

void TestEmpty() {
  const ThemeParse parse = ParseTheme("{}", kFolder);
  assert(parse.theme.has_value());
  assert(parse.warnings.empty());
  const Theme defaults;
  assert(parse.theme->name == "Default");
  assert(parse.theme->card_color == defaults.card_color);
  assert(parse.theme->title_font == defaults.title_font);
  assert(parse.theme->title_font.bundled);
  assert(parse.theme->landscape.card_width == kLandscapeLayout.card_width);
  assert(parse.theme->portrait.card_top == kPortraitLayout.card_top);
}

void TestInvalid() {
  for (const char* text : {"", "[]", "\"theme\"", "{\"name\": "}) {
    const ThemeParse parse = ParseTheme(text, kFolder);
    assert(!parse.theme.has_value());
    assert(!parse.error.empty());
  }
  const ThemeParse missing = LoadTheme("no/such/theme");
  assert(!missing.theme.has_value());
  assert(missing.error.find("theme.json") != std::string::npos);
}

void TestColors() {
  const ThemeParse parse = ParseTheme(R"({
    "colors": {"card": "#102030", "accent": "#a0B0c0d0",
               "title": "#12345", "message": "red", "status": 7,
               "glow": "#FFFFFF"}})",
                                      kFolder);
  assert(parse.theme.has_value());
  const Theme defaults;
  assert((parse.theme->card_color == ThemeColor{0x10, 0x20, 0x30, 255}));
  assert((parse.theme->accent_color == ThemeColor{0xa0, 0xb0, 0xc0, 0xd0}));
  // Bad values keep their defaults and warn.
  assert(parse.theme->title_color == defaults.title_color);
  assert(parse.theme->message_color == defaults.message_color);
  assert(parse.theme->status_color == defaults.status_color);
  assert(HasWarning(parse, "colors.title"));
  assert(HasWarning(parse, "colors.message"));
  assert(HasWarning(parse, "colors.status"));
  assert(HasWarning(parse, "colors.glow"));
  assert(parse.warnings.size() == 4);

  assert(HasWarning(ParseTheme(R"({"colors": "#FFFFFF"})", kFolder),
                    "\"colors\" should be an object"));
}

void TestFonts() {
  const ThemeParse parse = ParseTheme(R"({
    "fonts": {"title": "fonts/Display.ttf", "message": "./Body.ttf",
              "status": "../other/Font.ttf", "detail": "/etc/Font.ttf",
              "emoji": "Emoji.ttf"}})",
                                      kFolder);
  assert(parse.theme.has_value());
  assert(!parse.theme->title_font.bundled);
  assert(parse.theme->title_font.path == kFolder / "fonts/Display.ttf");
  assert(parse.theme->message_font.path == kFolder / "Body.ttf");
  // Outside the theme's folder: the bundled font stays.
  assert(parse.theme->status_font.bundled);
  assert(parse.theme->detail_font.bundled);
  assert(HasWarning(parse, "fonts.status"));
  assert(HasWarning(parse, "fonts.detail"));
  assert(HasWarning(parse, "fonts.emoji"));
  assert(parse.warnings.size() == 3);

  const ThemeParse sneaky =
      ParseTheme(R"({"fonts": {"title": "a/../../Font.ttf"}})", kFolder);
  assert(sneaky.theme->title_font.bundled);
  assert(HasWarning(sneaky, "fonts.title"));
}

void TestLayouts() {
  const ThemeParse parse = ParseTheme(R"({
    "name": "Night",
    "landscape": {"card_width": 800, "title_size": 60.5,
                  "card_top": -1, "message_size": 0, "status_left": "24",
                  "status_top": 99999, "canvas_width": 1920},
    "portrait": {"card_top": 300},
    "extra": true})",
                                      kFolder);
  assert(parse.theme.has_value());
  assert(parse.theme->name == "Night");
  assert(parse.theme->landscape.card_width == 800);
  assert(parse.theme->landscape.title_size == 60.5F);
  assert(parse.theme->portrait.card_top == 300);
  // Only the orientation it's set for changes.
  assert(parse.theme->portrait.card_width == kPortraitLayout.card_width);
  // Out of range, a string, and the canvas (not themeable) are refused.
  assert(parse.theme->landscape.card_top == kLandscapeLayout.card_top);
  assert(parse.theme->landscape.message_size == kLandscapeLayout.message_size);
  assert(parse.theme->landscape.status_left == kLandscapeLayout.status_left);
  assert(parse.theme->landscape.status_top == kLandscapeLayout.status_top);
  assert(parse.theme->landscape.canvas_width == kLandscapeLayout.canvas_width);
  assert(HasWarning(parse, "landscape.card_top"));
  assert(HasWarning(parse, "landscape.message_size"));
  assert(HasWarning(parse, "landscape.status_left"));
  assert(HasWarning(parse, "landscape.status_top"));
  assert(HasWarning(parse, "landscape.canvas_width"));
  assert(HasWarning(parse, "\"extra\""));
  assert(parse.warnings.size() == 6);

  assert(HasWarning(ParseTheme(R"({"name": ""})", kFolder), "\"name\""));
  assert(HasWarning(ParseTheme(R"({"portrait": []})", kFolder),
                    "\"portrait\" should be an object"));
}

// The example in the repository stays valid.
void TestExample() {
  const std::filesystem::path folder =
      std::filesystem::path(BOSON_SOURCE_DIR) / "examples/themes/teal";
  const ThemeParse parse = LoadTheme(folder);
  assert(parse.theme.has_value());
  assert(parse.warnings.empty());
  assert(parse.theme->name == "Teal");
  assert((parse.theme->accent_color == ThemeColor{0x2e, 0xc4, 0xb6, 255}));
}

void TestInstalledThemeFolder() {
  const std::filesystem::path pref = "pref";
  assert(InstalledThemeFolder(pref, "night") == pref / "themes" / "night");
  assert(InstalledThemeFolder(pref, "Night Mode") ==
         pref / "themes" / "Night Mode");
  for (const char* name : {"", ".", "..", "a/b", "a\\b", "C:night"}) {
    assert(!InstalledThemeFolder(pref, name).has_value());
  }
}

}  // namespace

int main() {
  TestEmpty();
  TestInvalid();
  TestColors();
  TestFonts();
  TestLayouts();
  TestExample();
  TestInstalledThemeFolder();
  return 0;
}
