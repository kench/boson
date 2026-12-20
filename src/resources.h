#ifndef BOSON_SRC_RESOURCES_H_
#define BOSON_SRC_RESOURCES_H_

#include <filesystem>
#include <optional>
#include <vector>

// Where the app's bundled files (fonts, ...) may be, given the folder
// SDL_GetBasePath() returns: that folder itself (Resources in the macOS
// bundle, or next to the executable in a build tree or on Windows), then
// ../share/boson (installed on Linux, including the Flatpak).
std::vector<std::filesystem::path> ResourceDirs(
    const std::filesystem::path& base_path);

// The first existing file at `relative` under ResourceDirs(base_path).
std::optional<std::filesystem::path> FindResource(
    const std::filesystem::path& base_path,
    const std::filesystem::path& relative);

#endif  // BOSON_SRC_RESOURCES_H_
