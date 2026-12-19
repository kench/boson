#ifndef BOSON_SRC_TWITCH_TOKEN_STORE_H_
#define BOSON_SRC_TWITCH_TOKEN_STORE_H_

#include <filesystem>
#include <optional>
#include <string>

namespace boson::twitch {

struct StoredTokens {
  std::string access_token;
  std::string refresh_token;
};

// Keeps Twitch tokens in a JSON file. Temporary until tokens move to the
// system keychain: on macOS and Linux the file is readable only by its
// owner (0600); on Windows it relies on the per-user folder it lives in.
class TokenStore {
 public:
  explicit TokenStore(std::filesystem::path path);

  // Returns the stored tokens, or nothing if the file is missing or invalid.
  std::optional<StoredTokens> Load() const;
  // Replaces the file's contents. Returns false on failure.
  bool Save(const StoredTokens& tokens) const;
  // Deletes the file. Returns false if it exists and can't be deleted.
  bool Clear() const;

  const std::filesystem::path& path() const { return path_; }

 private:
  std::filesystem::path path_;
};

}  // namespace boson::twitch

#endif  // BOSON_SRC_TWITCH_TOKEN_STORE_H_
