#ifndef BOSON_SRC_TWITCH_EVENTSUB_WORKER_H_
#define BOSON_SRC_TWITCH_EVENTSUB_WORKER_H_

#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "alert.h"
#include "twitch/auth-worker.h"
#include "twitch/eventsub.h"

namespace ix {
class WebSocket;
}  // namespace ix

namespace boson::twitch {

struct EventSubEvent {
  enum class Type {
    // Connected and subscribed; `text` says to what.
    kConnected,
    // Something happened on the channel; `text` describes it.
    kNotification,
    // A failure or disconnect worth logging; `text` says what.
    kProblem,
  };
  Type type = Type::kProblem;
  std::string text;
  // For kNotification, the alert to show, if any.
  std::optional<Alert> alert;
};

// Where EventSubWorker connects. Twitch's by default; tests point it at the
// Twitch CLI's mock server.
struct EventSubWorkerOptions {
  std::string url = kEventSubUrl;
  std::string subscriptions_url = kEventSubSubscriptionsUrl;
};

// Keeps an EventSub WebSocket connection to Twitch open on a background
// thread, subscribed to the signed-in user's channel, and queues what
// happens for the main thread. Follows Twitch's reconnect messages and
// reconnects with backoff after failures.
class EventSubWorker {
 public:
  using CredentialsFunction = std::function<std::optional<Credentials>()>;

  // `credentials` is called from the worker thread whenever it subscribes.
  EventSubWorker(std::string client_id, CredentialsFunction credentials,
                 EventSubWorkerOptions options = {});
  ~EventSubWorker();  // Closes the connection and stops the thread.

  EventSubWorker(const EventSubWorker&) = delete;
  EventSubWorker& operator=(const EventSubWorker&) = delete;

  // Returns and clears the events queued since the last call.
  std::vector<EventSubEvent> TakeEvents();

 private:
  // Something a socket reported, tagged with which socket.
  struct Inbound {
    int socket_id = 0;
    enum class Kind { kMessage, kClosed } kind = Kind::kMessage;
    std::string text;  // Message text, or why the socket closed.
  };

  void Run();
  std::unique_ptr<ix::WebSocket> Open(const std::string& url, int socket_id);
  // Waits for the next inbound item until `deadline`. Returns nullopt on
  // timeout or when stopping (check stopping()).
  std::optional<Inbound> Next(std::chrono::steady_clock::time_point deadline);
  bool Wait(std::chrono::seconds duration);
  bool stopping();
  void Push(Inbound inbound);
  void Report(EventSubEvent::Type type, std::string text,
              std::optional<Alert> alert = std::nullopt);

  std::string client_id_;
  CredentialsFunction credentials_;
  EventSubWorkerOptions options_;

  std::mutex mutex_;
  std::condition_variable wake_;
  bool stopping_ = false;              // Guarded by mutex_.
  std::deque<Inbound> inbox_;          // Guarded by mutex_.
  std::vector<EventSubEvent> events_;  // Guarded by mutex_.

  std::thread thread_;  // Last, so it starts after the members it uses.
};

}  // namespace boson::twitch

#endif  // BOSON_SRC_TWITCH_EVENTSUB_WORKER_H_
