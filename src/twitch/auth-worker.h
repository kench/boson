#ifndef BOSON_SRC_TWITCH_AUTH_WORKER_H_
#define BOSON_SRC_TWITCH_AUTH_WORKER_H_

#include <condition_variable>
#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "twitch/authenticator.h"

namespace boson::twitch {

// What other Twitch code needs to call the API as the signed-in user.
struct Credentials {
  std::string access_token;
  std::string user_id;
  std::string login;
};

// Runs Twitch sign-in and the hourly token validation on a background
// thread, and queues AuthEvents for the main thread to pick up.
class AuthWorker {
 public:
  AuthWorker(Authenticator::Options options, std::filesystem::path token_path);
  ~AuthWorker();  // Stops the thread; may wait for one HTTP request.

  AuthWorker(const AuthWorker&) = delete;
  AuthWorker& operator=(const AuthWorker&) = delete;

  // Returns and clears the events queued since the last call.
  std::vector<AuthEvent> TakeEvents();

  // The current token and user while signed in. Safe from any thread; the
  // token changes when it's refreshed, so ask again rather than keeping it.
  std::optional<Credentials> credentials() const;

 private:
  void Run();
  bool Wait(int seconds);
  void Push(const AuthEvent& event);
  void SetCredentials(const Authenticator& authenticator);

  Authenticator::Options options_;
  std::filesystem::path token_path_;

  mutable std::mutex mutex_;
  std::condition_variable wake_;
  bool stopping_ = false;                   // Guarded by mutex_.
  std::vector<AuthEvent> events_;           // Guarded by mutex_.
  std::optional<Credentials> credentials_;  // Guarded by mutex_.

  std::thread thread_;  // Last, so it starts after the members it uses.
};

}  // namespace boson::twitch

#endif  // BOSON_SRC_TWITCH_AUTH_WORKER_H_
