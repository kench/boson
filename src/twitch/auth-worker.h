#ifndef BOSON_SRC_TWITCH_AUTH_WORKER_H_
#define BOSON_SRC_TWITCH_AUTH_WORKER_H_

#include <condition_variable>
#include <filesystem>
#include <mutex>
#include <thread>
#include <vector>

#include "twitch/authenticator.h"

namespace boson::twitch {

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

 private:
  void Run();
  bool Wait(int seconds);
  void Push(const AuthEvent& event);

  Authenticator::Options options_;
  std::filesystem::path token_path_;

  std::mutex mutex_;
  std::condition_variable wake_;
  bool stopping_ = false;          // Guarded by mutex_.
  std::vector<AuthEvent> events_;  // Guarded by mutex_.

  std::thread thread_;  // Last, so it starts after the members it uses.
};

}  // namespace boson::twitch

#endif  // BOSON_SRC_TWITCH_AUTH_WORKER_H_
