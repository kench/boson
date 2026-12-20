#include "resources.h"

#include <system_error>

std::vector<std::filesystem::path> ResourceDirs(
    const std::filesystem::path& base_path) {
  return {base_path, base_path / ".." / "share" / "boson"};
}

std::optional<std::filesystem::path> FindResource(
    const std::filesystem::path& base_path,
    const std::filesystem::path& relative) {
  for (const std::filesystem::path& dir : ResourceDirs(base_path)) {
    const std::filesystem::path candidate = dir / relative;
    std::error_code error;
    if (std::filesystem::is_regular_file(candidate, error)) {
      return candidate.lexically_normal();
    }
  }
  return std::nullopt;
}
