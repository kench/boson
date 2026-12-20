// Runs EventSubWorker against the Twitch CLI's mock EventSub WebSocket server
// (https://dev.twitch.tv/docs/cli/websocket-event-command/): subscribing,
// receiving each event type Boson subscribes to, and following a
// Twitch-requested reconnect.
//
// Needs the server running at kServer (started with
// `twitch event websocket start-server -S`) and BOSON_TWITCH_CLI set to the
// `twitch` executable; otherwise it reports itself skipped. CI runs it on
// Linux.

// Keep assert() active in every build type.
#undef NDEBUG
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <iterator>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "twitch/auth-worker.h"
#include "twitch/eventsub-worker.h"
#include "twitch/eventsub.h"

namespace {

using boson::twitch::Credentials;
using boson::twitch::EventSubEvent;
using boson::twitch::EventSubWorker;
using boson::twitch::EventSubWorkerOptions;
using std::chrono::seconds;

// ctest's SKIP_RETURN_CODE for this test.
constexpr int kSkipped = 77;
constexpr char kServer[] = "127.0.0.1:8080";
// The mock server accepts any user; it doesn't check tokens.
constexpr char kClientId[] = "boson-test-client";

// Collects the worker's events and waits for them.
class Events {
 public:
  explicit Events(EventSubWorker& worker) : worker_(worker) {}

  // Waits up to `timeout` for an event matching `match`, then returns it.
  std::optional<EventSubEvent> WaitFor(
      const std::function<bool(const EventSubEvent&)>& match, seconds timeout) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline) {
      for (EventSubEvent& event : worker_.TakeEvents()) {
        std::printf("  event %d: %s%s%s\n", static_cast<int>(event.type),
                    event.text.c_str(), event.alert ? " / alert: " : "",
                    event.alert ? event.alert->title.c_str() : "");
        all_.push_back(event);
        if (!found_ && match(event)) {
          found_ = event;
        }
      }
      if (found_) {
        return std::exchange(found_, std::nullopt);
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    return std::nullopt;
  }

  // Events seen so far, matched or not.
  const std::vector<EventSubEvent>& all() const { return all_; }

 private:
  EventSubWorker& worker_;
  std::vector<EventSubEvent> all_;
  std::optional<EventSubEvent> found_;
};

// Runs a Twitch CLI command, e.g. "event websocket reconnect".
void RunCli(const std::string& cli, const std::string& args) {
  const std::string command = "\"" + cli + "\" " + args;
  std::printf("$ twitch %s\n", args.c_str());
  std::fflush(stdout);
  // The test drives the CLI, so it runs commands; `cli` comes from CI.
  // NOLINTNEXTLINE(bugprone-command-processor)
  const int status = std::system(command.c_str());
  assert(status == 0);
}

// Triggers `type` (at `version`) and waits for its notification. Returns its
// alert title, or "" if it has none.
std::string Trigger(const std::string& cli, Events& events,
                    const std::string& type, const std::string& version) {
  RunCli(cli, "event trigger " + type +
                  " --transport=websocket --version=" + version);
  const std::optional<EventSubEvent> event = events.WaitFor(
      [](const EventSubEvent& e) {
        return e.type == EventSubEvent::Type::kNotification;
      },
      seconds(10));
  assert(event);
  return event->alert ? event->alert->title : "";
}

bool Contains(const std::string& text, const std::string& part) {
  return text.find(part) != std::string::npos;
}

// Triggers every alert type Boson subscribes to and checks each one's alert.
void TriggerAlerts(const std::string& cli, Events& events) {
  assert(Contains(Trigger(cli, events, "channel.follow", "2"), " followed!"));
  // "subscribe", not "channel.subscribe": the CLI maps both its "subscribe"
  // and "gift" triggers to channel.subscribe and picks one at random (Go map
  // order) when given the event name, so half the time it sends a gifted sub,
  // which rightly has no alert.
  assert(Contains(Trigger(cli, events, "subscribe", "1"), " subscribed!"));
  assert(Contains(Trigger(cli, events, "channel.subscription.gift", "1"),
                  " gifted "));
  assert(Contains(Trigger(cli, events, "channel.subscription.message", "1"),
                  " resubscribed for "));
  assert(Contains(Trigger(cli, events, "channel.cheer", "1"), " cheered "));
  assert(Contains(Trigger(cli, events, "channel.raid", "1"), " is raiding!"));
  // These update the status bar only.
  assert(Trigger(cli, events, "stream.online", "1").empty());
  assert(Trigger(cli, events, "channel.update", "2").empty());
}

}  // namespace

int main() {
  // Unbuffered, so the events print even when an assert aborts.
  std::setvbuf(stdout, nullptr, _IONBF, 0);
  const char* cli = std::getenv("BOSON_TWITCH_CLI");
  if (cli == nullptr || *cli == '\0') {
    std::puts("eventsub-twitch-cli: skipped (BOSON_TWITCH_CLI isn't set)");
    return kSkipped;
  }

  EventSubWorkerOptions options;
  options.url = std::string("ws://") + kServer + "/ws";
  options.subscriptions_url =
      std::string("http://") + kServer + "/eventsub/subscriptions";
  EventSubWorker worker(
      kClientId,
      [] {
        return std::optional<Credentials>(
            Credentials{"mock-token", "12345", "boson_test"});
      },
      options);
  Events events(worker);

  // Every subscription is accepted by the mock's validation (type, version,
  // transport and session).
  const std::optional<EventSubEvent> connected = events.WaitFor(
      [](const EventSubEvent& e) {
        return e.type == EventSubEvent::Type::kConnected;
      },
      seconds(15));
  assert(connected);
  const std::string all_types =
      "(" + std::to_string(std::size(boson::twitch::kChannelSubscriptions)) +
      " of " + std::to_string(std::size(boson::twitch::kChannelSubscriptions)) +
      " event types)";
  assert(Contains(connected->text, all_types));

  TriggerAlerts(cli, events);

  // The server sends session_reconnect; the worker connects to the new URL,
  // keeps its subscriptions (no second "connected"), and the old server
  // drops the old connection after 30 seconds.
  RunCli(cli, "event websocket reconnect");
  std::this_thread::sleep_for(seconds(2));
  // Notifications only reach the new connection if the subscriptions moved
  // with it (the server runs with -S).
  assert(Contains(Trigger(cli, events, "channel.follow", "2"), " followed!"));
  std::puts("Waiting for the old server to close the old connection...");
  events.WaitFor([](const EventSubEvent&) { return false; }, seconds(35));
  assert(Contains(Trigger(cli, events, "channel.follow", "2"), " followed!"));

  for (const EventSubEvent& event : events.all()) {
    assert(event.type != EventSubEvent::Type::kProblem);
  }
  int connected_count = 0;
  for (const EventSubEvent& event : events.all()) {
    connected_count += event.type == EventSubEvent::Type::kConnected ? 1 : 0;
  }
  assert(connected_count == 1);  // Only the first connection subscribed.

  std::puts("eventsub-twitch-cli: all tests passed");
  return 0;
}
