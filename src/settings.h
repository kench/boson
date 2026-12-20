#ifndef BOSON_SRC_SETTINGS_H_
#define BOSON_SRC_SETTINGS_H_

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

#include "theme.h"

// The file, in the per-user folder from SDL_GetPrefPath(), that holds the
// settings. The app writes it with the defaults if it's missing.
inline constexpr char kSettingsFile[] = "settings.json";

// What the user can change, kept in kSettingsFile as a JSON object, e.g.
// {"vertical": true, "theme": "default"}. Fields missing from the file keep
// their defaults.
struct Settings {
  // Also draw the vertical (9:16) overlay: shared over Spout on Windows and
  // Syphon on macOS, shown in a second window on Linux.
  bool vertical = false;
  // The theme to draw with: kDefaultThemeName for the look built into the
  // app, or the name of a folder in the themes folder (see theme.h).
  std::string theme = kDefaultThemeName;
};

// Parses a settings file's contents. Fields that are missing or of the wrong
// type keep their defaults, and unknown fields are ignored. Returns nothing
// if `text` isn't a JSON object.
std::optional<Settings> ParseSettings(std::string_view text);

// The JSON text of `settings`, every field included, as the app writes it.
std::string SerializeSettings(const Settings& settings);

// How LoadSettings() went.
enum class SettingsSource {
  kFile,     // Read from the file.
  kCreated,  // There was no file: the defaults, now saved to it.
  kDefaults  // The file is invalid or can't be written: the defaults, and
             // the file is left alone.
};

struct LoadedSettings {
  Settings settings;
  SettingsSource source = SettingsSource::kDefaults;
};

// Reads the settings from `path`. If there's no file, writes one with the
// defaults, so there's something to edit.
LoadedSettings LoadSettings(const std::filesystem::path& path);

#endif  // BOSON_SRC_SETTINGS_H_
