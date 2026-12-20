#include "settings.h"

#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>
#include <system_error>

namespace {

constexpr char kVerticalKey[] = "vertical";
constexpr char kThemeKey[] = "theme";

// Sets `*value` from `data[key]` if that's a boolean.
void ReadBool(const nlohmann::json& data, const char* key, bool* value) {
  const auto it = data.find(key);
  if (it != data.end() && it->is_boolean()) {
    *value = it->get<bool>();
  }
}

// Sets `*value` from `data[key]` if that's a non-empty string.
void ReadString(const nlohmann::json& data, const char* key,
                std::string* value) {
  const auto it = data.find(key);
  if (it != data.end() && it->is_string() && !it->get<std::string>().empty()) {
    *value = it->get<std::string>();
  }
}

// Writes `contents` to a temporary file, then renames it to `path`, so a
// crash never leaves a half-written file.
bool WriteFile(const std::filesystem::path& path, const std::string& contents) {
  std::filesystem::path temp = path;
  temp += ".tmp";
  std::ofstream out(temp, std::ios::binary | std::ios::trunc);
  out << contents;
  out.close();
  std::error_code error;
  if (!out) {
    std::filesystem::remove(temp, error);
    return false;
  }
  std::filesystem::rename(temp, path, error);
  if (error) {
    std::filesystem::remove(temp, error);
    return false;
  }
  return true;
}

}  // namespace

std::optional<Settings> ParseSettings(std::string_view text) {
  const nlohmann::json data = nlohmann::json::parse(text, /*cb=*/nullptr,
                                                    /*allow_exceptions=*/false);
  if (!data.is_object()) {
    return std::nullopt;
  }
  Settings settings;
  ReadBool(data, kVerticalKey, &settings.vertical);
  ReadString(data, kThemeKey, &settings.theme);
  return settings;
}

std::string SerializeSettings(const Settings& settings) {
  const nlohmann::json data = {{kVerticalKey, settings.vertical},
                               {kThemeKey, settings.theme}};
  return data.dump(/*indent=*/2) + "\n";
}

LoadedSettings LoadSettings(const std::filesystem::path& path) {
  std::error_code error;
  if (!std::filesystem::exists(path, error)) {
    if (error) {
      return {};
    }
    const Settings defaults;
    return {defaults, WriteFile(path, SerializeSettings(defaults))
                          ? SettingsSource::kCreated
                          : SettingsSource::kDefaults};
  }
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    return {};
  }
  const std::string contents((std::istreambuf_iterator<char>(in)),
                             std::istreambuf_iterator<char>());
  if (std::optional<Settings> settings = ParseSettings(contents)) {
    return {*settings, SettingsSource::kFile};
  }
  return {};
}
