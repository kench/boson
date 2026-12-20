#include "twitch/eventsub-worker.h"

#include <ixwebsocket/IXWebSocket.h>

#include <algorithm>
#include <iterator>
#include <utility>

#include "twitch/eventsub.h"
#include "twitch/ix-http-client.h"

namespace boson::twitch {
namespace {

using Clock = std::chrono::steady_clock;

// Delay before reconnecting after a failure; doubles up to the maximum.
constexpr std::chrono::seconds kFirstBackoff{2};
constexpr std::chrono::seconds kMaxBackoff{60};
// How often to check for credentials while not signed in.
constexpr std::chrono::seconds kCredentialsPoll{5};

}  // namespace

EventSubWorker::EventSubWorker(std::string client_id,
                               CredentialsFunction credentials,
                               EventSubWorkerOptions options)
    : client_id_(std::move(client_id)),
      credentials_(std::move(credentials)),
      options_(std::move(options)),
      thread_(&EventSubWorker::Run, this) {}

EventSubWorker::~EventSubWorker() {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    stopping_ = true;
  }
  wake_.notify_all();
  thread_.join();
}

std::vector<EventSubEvent> EventSubWorker::TakeEvents() {
  std::lock_guard<std::mutex> lock(mutex_);
  return std::exchange(events_, {});
}

void EventSubWorker::Run() {
  IxHttpClient http;
  EventSubSession session;
  // `active` is the connection in use. During a Twitch-requested reconnect,
  // `next` is the new one, which takes over once it's welcomed.
  std::unique_ptr<ix::WebSocket> active;
  std::unique_ptr<ix::WebSocket> next;
  int active_id = 0;
  int next_id = 0;
  int last_id = 0;
  std::chrono::seconds backoff = kFirstBackoff;

  const auto fail = [&](const std::string& why) {
    Report(EventSubEvent::Type::kProblem,
           why + "; reconnecting in " + std::to_string(backoff.count()) + "s");
    next.reset();
    active.reset();
    const bool keep_going = Wait(backoff);
    backoff = std::min(backoff * 2, kMaxBackoff);
    return keep_going;
  };

  while (!stopping()) {
    if (active == nullptr) {
      if (!credentials_()) {
        if (!Wait(kCredentialsPoll)) {
          break;
        }
        continue;
      }
      active_id = ++last_id;
      active = Open(options_.url, active_id);
      session.Start(Clock::now());
    }

    const std::optional<Inbound> item = Next(session.deadline());
    if (stopping()) {
      break;
    }
    if (!item) {
      if (!fail("Lost the EventSub connection (no messages)")) {
        break;
      }
      continue;
    }

    const bool from_next = next != nullptr && item->socket_id == next_id;
    if (!from_next && item->socket_id != active_id) {
      continue;  // A socket that's already been replaced.
    }
    if (item->kind == Inbound::Kind::kClosed) {
      if (from_next) {
        next.reset();
        Report(EventSubEvent::Type::kProblem,
               "EventSub reconnect failed: " + item->text);
      } else if (!fail("EventSub disconnected: " + item->text)) {
        break;
      }
      continue;
    }

    const EventSubMessage message = session.OnMessage(item->text, Clock::now());
    switch (message.type) {
      case EventSubMessage::Type::kWelcome:
        backoff = kFirstBackoff;
        if (from_next) {
          // Subscriptions carried over; switch to the new connection.
          active = std::move(next);
          active_id = next_id;
          break;
        }
        if (const std::optional<Credentials> credentials = credentials_()) {
          const std::vector<std::string> problems = SubscribeToChannel(
              http, client_id_, credentials->access_token, credentials->user_id,
              message.session_id, options_.subscriptions_url);
          for (const std::string& problem : problems) {
            Report(EventSubEvent::Type::kProblem, problem);
          }
          const std::size_t total = std::size(kChannelSubscriptions);
          if (problems.size() < total) {
            Report(EventSubEvent::Type::kConnected,
                   "Listening for events on " + credentials->login +
                       "'s channel (" +
                       std::to_string(total - problems.size()) + " of " +
                       std::to_string(total) + " event types)");
          }
        }
        break;
      case EventSubMessage::Type::kNotification:
        Report(EventSubEvent::Type::kNotification, message.text, message.alert);
        break;
      case EventSubMessage::Type::kReconnect:
        if (!from_next) {
          next_id = ++last_id;
          next = Open(message.reconnect_url, next_id);
        }
        break;
      case EventSubMessage::Type::kRevocation:
        Report(EventSubEvent::Type::kProblem,
               "Twitch cancelled the " + message.subscription_type +
                   " subscription (" + message.text + ")");
        break;
      case EventSubMessage::Type::kKeepalive:
      case EventSubMessage::Type::kIgnored:
        break;
    }
  }
  // Destroying the sockets stops their threads before `this` goes away.
  next.reset();
  active.reset();
}

std::unique_ptr<ix::WebSocket> EventSubWorker::Open(const std::string& url,
                                                    int socket_id) {
  auto socket = std::make_unique<ix::WebSocket>();
  socket->setUrl(url);
  // This class decides when and where to reconnect.
  socket->disableAutomaticReconnection();
  socket->setOnMessageCallback([this, socket_id](
                                   const ix::WebSocketMessagePtr& message) {
    switch (message->type) {
      case ix::WebSocketMessageType::Message:
        Push({socket_id, Inbound::Kind::kMessage, message->str});
        break;
      case ix::WebSocketMessageType::Close:
        Push({socket_id, Inbound::Kind::kClosed,
              DescribeCloseCode(message->closeInfo.code)});
        break;
      case ix::WebSocketMessageType::Error:
        Push({socket_id, Inbound::Kind::kClosed, message->errorInfo.reason});
        break;
      default:
        break;
    }
  });
  socket->start();
  return socket;
}

std::optional<EventSubWorker::Inbound> EventSubWorker::Next(
    Clock::time_point deadline) {
  std::unique_lock<std::mutex> lock(mutex_);
  wake_.wait_until(lock, deadline,
                   [this] { return stopping_ || !inbox_.empty(); });
  if (stopping_ || inbox_.empty()) {
    return std::nullopt;
  }
  Inbound item = std::move(inbox_.front());
  inbox_.pop_front();
  return item;
}

bool EventSubWorker::Wait(std::chrono::seconds duration) {
  std::unique_lock<std::mutex> lock(mutex_);
  wake_.wait_for(lock, duration, [this] { return stopping_; });
  // Anything from sockets closed while waiting is stale.
  inbox_.clear();
  return !stopping_;
}

bool EventSubWorker::stopping() {
  std::lock_guard<std::mutex> lock(mutex_);
  return stopping_;
}

void EventSubWorker::Push(Inbound inbound) {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    inbox_.push_back(std::move(inbound));
  }
  wake_.notify_all();
}

void EventSubWorker::Report(EventSubEvent::Type type, std::string text,
                            std::optional<Alert> alert) {
  std::lock_guard<std::mutex> lock(mutex_);
  events_.push_back({type, std::move(text), std::move(alert)});
}

}  // namespace boson::twitch
