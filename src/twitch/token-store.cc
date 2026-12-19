#include "twitch/token-store.h"

#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>
#include <system_error>
#include <utility>

#if !defined(_WIN32)
#include <fcntl.h>
#include <unistd.h>
#endif

namespace boson::twitch {
namespace {

// Writes `contents` to `path`, creating it readable and writable only by
// its owner where the platform supports that.
bool WriteOwnerOnly(const std::filesystem::path& path,
                    const std::string& contents) {
#if defined(_WIN32)
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  out << contents;
  out.close();
  return static_cast<bool>(out);
#else
  const int fd =
      open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
  if (fd < 0) {
    return false;
  }
  size_t written = 0;
  while (written < contents.size()) {
    const ssize_t n =
        write(fd, contents.data() + written, contents.size() - written);
    if (n <= 0) {
      close(fd);
      return false;
    }
    written += static_cast<size_t>(n);
  }
  return close(fd) == 0;
#endif
}

}  // namespace

TokenStore::TokenStore(std::filesystem::path path) : path_(std::move(path)) {}

std::optional<StoredTokens> TokenStore::Load() const {
  std::ifstream in(path_, std::ios::binary);
  if (!in) {
    return std::nullopt;
  }
  const std::string contents((std::istreambuf_iterator<char>(in)),
                             std::istreambuf_iterator<char>());
  const nlohmann::json data = nlohmann::json::parse(contents, /*cb=*/nullptr,
                                                    /*allow_exceptions=*/false);
  if (!data.is_object()) {
    return std::nullopt;
  }
  const auto access = data.find("access_token");
  const auto refresh = data.find("refresh_token");
  if (access == data.end() || !access->is_string() || refresh == data.end() ||
      !refresh->is_string() || refresh->get<std::string>().empty()) {
    return std::nullopt;
  }
  return StoredTokens{access->get<std::string>(), refresh->get<std::string>()};
}

bool TokenStore::Save(const StoredTokens& tokens) const {
  const nlohmann::json data = {{"access_token", tokens.access_token},
                               {"refresh_token", tokens.refresh_token}};
  // Write a temporary file, then rename it over the real one, so a crash
  // never leaves a half-written token file.
  std::filesystem::path temp = path_;
  temp += ".tmp";
  std::error_code error;
  // A leftover temporary file would keep its old permissions.
  std::filesystem::remove(temp, error);
  if (!WriteOwnerOnly(temp, data.dump())) {
    return false;
  }
  std::filesystem::rename(temp, path_, error);
  if (error) {
    std::filesystem::remove(temp, error);
    return false;
  }
  return true;
}

bool TokenStore::Clear() const {
  std::error_code error;
  std::filesystem::remove(path_, error);
  return !error;
}

}  // namespace boson::twitch
