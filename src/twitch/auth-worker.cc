#include "twitch/auth-worker.h"

#include <chrono>
#include <utility>

#include "twitch/ix-http-client.h"
#include "twitch/token-store.h"

namespace boson::twitch {
namespace {

// Twitch requires validating the token hourly.
constexpr int kValidateEverySeconds = 60 * 60;
// Wait before trying again after a failed sign-in.
constexpr int kRetrySignInSeconds = 60;

}  // namespace

AuthWorker::AuthWorker(Authenticator::Options options,
                       std::filesystem::path token_path)
    : options_(std::move(options)),
      token_path_(std::move(token_path)),
      thread_(&AuthWorker::Run, this) {}

AuthWorker::~AuthWorker() {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    stopping_ = true;
  }
  wake_.notify_all();
  thread_.join();
}

std::vector<AuthEvent> AuthWorker::TakeEvents() {
  std::lock_guard<std::mutex> lock(mutex_);
  return std::exchange(events_, {});
}

void AuthWorker::Run() {
  IxHttpClient http;
  const TokenStore store(token_path_);
  Authenticator authenticator(
      options_, http, store, [this](int seconds) { return Wait(seconds); },
      [this](const AuthEvent& event) { Push(event); });

  while (true) {
    if (!authenticator.SignIn()) {
      if (!Wait(kRetrySignInSeconds)) {
        return;
      }
      continue;
    }
    // SignIn() just validated the token, so wait before the next check.
    do {
      if (!Wait(kValidateEverySeconds)) {
        return;
      }
    } while (authenticator.Validate());
  }
}

bool AuthWorker::Wait(int seconds) {
  std::unique_lock<std::mutex> lock(mutex_);
  wake_.wait_for(lock, std::chrono::seconds(seconds),
                 [this] { return stopping_; });
  return !stopping_;
}

void AuthWorker::Push(const AuthEvent& event) {
  std::lock_guard<std::mutex> lock(mutex_);
  events_.push_back(event);
}

}  // namespace boson::twitch
