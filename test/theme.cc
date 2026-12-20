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

void TestImages() {
  const ThemeParse parse = ParseTheme(R"({"images": {
      "card": {"file": "art/card.png",
               "slices": {"left": 40, "top": 24, "right": 24, "bottom": 24},
               "scale": 0.5},
      "status_bar": {"file": "bar.png"}}})",
                                      kFolder);
  assert(parse.theme.has_value());
  assert(parse.warnings.empty());
  assert((parse.theme->card_image ==
          ThemeImage{kFolder / "art/card.png", 40, 24, 24, 24, 0.5F}));
  assert((parse.theme->status_bar_image == ThemeImage{kFolder / "bar.png"}));
  assert(!Theme{}.card_image.has_value());

  // Without a usable file there's no image; other bad fields are skipped.
  for (const char* text : {
           R"({"images": {"card": {}}})",
           R"({"images": {"card": {"file": "../card.png"}}})",
           R"({"images": {"card": {"file": "/card.png"}}})",
           R"({"images": {"card": {"file": 3}}})",
           R"({"images": {"card": "card.png"}})",
       }) {
    const ThemeParse bad = ParseTheme(text, kFolder);
    assert(bad.theme.has_value());
    assert(!bad.theme->card_image.has_value());
    assert(!bad.warnings.empty());
  }
  const ThemeParse partly = ParseTheme(R"({"images": {"card": {
      "file": "card.png", "scale": 0, "shine": 1,
      "slices": {"left": -1, "top": 2.5, "right": 5000, "bottom": 8,
                 "middle": 1}}}})",
                                       kFolder);
  assert((partly.theme->card_image ==
          ThemeImage{kFolder / "card.png", 0, 0, 0, 8, 1}));
  assert(HasWarning(partly, "\"images.card.scale\""));
  assert(HasWarning(partly, "unknown field \"images.card.shine\""));
  assert(HasWarning(partly, "\"images.card.slices.left\""));
  assert(HasWarning(partly, "\"images.card.slices.top\""));
  assert(HasWarning(partly, "\"images.card.slices.right\""));
  assert(HasWarning(partly, "unknown field \"images.card.slices.middle\""));
  assert(HasWarning(
      ParseTheme(R"({"images": {"badge": {"file": "b.png"}}})", kFolder),
      "unknown image \"images.badge\""));
  assert(HasWarning(ParseTheme(R"({"images": []})", kFolder),
                    "\"images\" should be an object"));
}

void TestImageProblem() {
  const ThemeImage image = {"card.png", 10, 10, 4, 4};
  assert(!ThemeImageProblem(image, 21, 9).has_value());
  assert(ThemeImageProblem(image, 20, 9).has_value());  // No middle column.
  assert(ThemeImageProblem(image, 21, 8).has_value());  // No middle row.
  assert(ThemeImageProblem(ThemeImage{}, 0, 1).has_value());
  assert(!ThemeImageProblem(ThemeImage{}, 1, 1).has_value());
  assert(!ThemeImageProblem(ThemeImage{}, kMaxThemeImageSide, 1).has_value());
  assert(
      ThemeImageProblem(ThemeImage{}, kMaxThemeImageSide + 1, 1).has_value());
}

// The examples in the repository stay valid.
void TestExample() {
  const std::filesystem::path folder =
      std::filesystem::path(BOSON_SOURCE_DIR) / "examples/themes/teal";
  const ThemeParse parse = LoadTheme(folder);
  assert(parse.theme.has_value());
  assert(parse.warnings.empty());
  assert(parse.theme->name == "Teal");
  assert((parse.theme->accent_color == ThemeColor{0x2e, 0xc4, 0xb6, 255}));

  const std::filesystem::path framed =
      std::filesystem::path(BOSON_SOURCE_DIR) / "examples/themes/framed";
  const ThemeParse framed_parse = LoadTheme(framed);
  assert(framed_parse.theme.has_value());
  assert(framed_parse.warnings.empty());
  assert(framed_parse.theme->card_image.has_value());
  assert(framed_parse.theme->status_bar_image.has_value());
  assert(std::filesystem::exists(framed_parse.theme->card_image->path));
  assert(std::filesystem::exists(framed_parse.theme->status_bar_image->path));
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
  TestImages();
  TestImageProblem();
  TestExample();
  TestInstalledThemeFolder();
  return 0;
}
