// Keep assert() active in every build type.
#undef NDEBUG
#include "settings.h"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <system_error>

namespace {

std::string ReadFile(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void TestParse() {
  std::optional<Settings> settings = ParseSettings("{}");
  assert(settings.has_value());
  assert(!settings->vertical);
  assert(settings->theme == kDefaultThemeName);

  settings = ParseSettings(R"({"vertical": true, "theme": "night"})");
  assert(settings.has_value());
  assert(settings->vertical);
  assert(settings->theme == "night");

  // Wrong types keep the default; unknown fields are ignored.
  settings = ParseSettings(R"({"vertical": "yes", "theme": 3, "future": 1})");
  assert(settings.has_value());
  assert(!settings->vertical);
  assert(settings->theme == kDefaultThemeName);
  settings = ParseSettings(R"({"theme": ""})");
  assert(settings.has_value());
  assert(settings->theme == kDefaultThemeName);

  assert(!ParseSettings("").has_value());
  assert(!ParseSettings("[true]").has_value());
  assert(!ParseSettings("{\"vertical\": tru").has_value());
}

void TestSerialize() {
  Settings settings;
  settings.vertical = true;
  settings.theme = "night";
  const std::optional<Settings> round_trip =
      ParseSettings(SerializeSettings(settings));
  assert(round_trip.has_value());
  assert(round_trip->vertical);
  assert(round_trip->theme == "night");
  assert(SerializeSettings(Settings{}) ==
         "{\n  \"theme\": \"default\",\n  \"vertical\": false\n}\n");
}

void TestLoad() {
  const std::filesystem::path dir =
      std::filesystem::temp_directory_path() / "boson-settings-test";
  std::error_code error;
  std::filesystem::remove_all(dir, error);
  std::filesystem::create_directories(dir);
  const std::filesystem::path path = dir / kSettingsFile;

  // No file: the defaults, written out.
  LoadedSettings loaded = LoadSettings(path);
  assert(loaded.source == SettingsSource::kCreated);
  assert(!loaded.settings.vertical);
  assert(ReadFile(path) == SerializeSettings(Settings{}));
  assert(!std::filesystem::exists(dir / "settings.json.tmp"));

  {
    std::ofstream(path, std::ios::trunc) << R"({"vertical": true})";
  }
  loaded = LoadSettings(path);
  assert(loaded.source == SettingsSource::kFile);
  assert(loaded.settings.vertical);

  // An invalid file gives the defaults and is left alone.
  {
    std::ofstream(path, std::ios::trunc) << "not json";
  }
  loaded = LoadSettings(path);
  assert(loaded.source == SettingsSource::kDefaults);
  assert(!loaded.settings.vertical);
  assert(ReadFile(path) == "not json");

  // A folder that doesn't exist can't be written to.
  loaded = LoadSettings(dir / "missing" / kSettingsFile);
  assert(loaded.source == SettingsSource::kDefaults);

  std::filesystem::remove_all(dir, error);
}

}  // namespace

int main() {
  TestParse();
  TestSerialize();
  TestLoad();
  return 0;
}
