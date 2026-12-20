#ifndef BOSON_SRC_TWITCH_EVENTSUB_H_
#define BOSON_SRC_TWITCH_EVENTSUB_H_

#include <chrono>
#include <cstddef>
#include <deque>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

#include "alert.h"
#include "twitch/http.h"

namespace boson::twitch {

// Twitch EventSub over WebSocket:
// https://dev.twitch.tv/docs/eventsub/handling-websocket-events/
inline constexpr char kEventSubUrl[] =
    "wss://eventsub.wss.twitch.tv/ws?keepalive_timeout_seconds=30";
inline constexpr char kEventSubSubscriptionsUrl[] =
    "https://api.twitch.tv/helix/eventsub/subscriptions";

// Which condition fields a subscription takes; all are the user's own ID.
enum class SubscriptionCondition {
  kBroadcaster,              // broadcaster_user_id
  kBroadcasterAndModerator,  // broadcaster_user_id and moderator_user_id
  kToBroadcaster,            // to_broadcaster_user_id (raids into the channel)
};

// A subscription the app makes for the signed-in user's own channel.
struct SubscriptionType {
  const char* type;
  const char* version;
  SubscriptionCondition condition = SubscriptionCondition::kBroadcaster;
};
inline constexpr SubscriptionType kChannelSubscriptions[] = {
    {"stream.online", "1"},
    {"channel.update", "2"},
    // moderator:read:followers
    {"channel.follow", "2", SubscriptionCondition::kBroadcasterAndModerator},
    // channel:read:subscriptions
    {"channel.subscribe", "1"},
    {"channel.subscription.gift", "1"},
    {"channel.subscription.message", "1"},
    // bits:read
    {"channel.cheer", "1"},
    {"channel.raid", "1", SubscriptionCondition::kToBroadcaster},
};
// The OAuth scopes kChannelSubscriptions need, for sign-in to ask for.
inline constexpr char kChannelScopes[] =
    "bits:read channel:read:subscriptions moderator:read:followers";

// JSON body for POST kEventSubSubscriptionsUrl, delivering `type` for
// `broadcaster_user_id` to WebSocket session `session_id`.
std::string SubscriptionRequestBody(const SubscriptionType& type,
                                    const std::string& broadcaster_user_id,
                                    const std::string& session_id);

// Subscribes session `session_id` to kChannelSubscriptions for the user's
// own channel. Returns a description of each failure; empty means success.
std::vector<std::string> SubscribeToChannel(HttpClient& http,
                                            const std::string& client_id,
                                            const std::string& access_token,
                                            const std::string& user_id,
                                            const std::string& session_id);

// Explains a WebSocket close code, including Twitch's 4000-4007.
std::string DescribeCloseCode(int code);

// One line describing a notification's event for the log.
std::string DescribeNotification(std::string_view subscription_type,
                                 std::string_view event_json);

// The on-screen alert for a notification, or nullopt if it isn't one viewers
// would celebrate (stream.online, channel.update, or a sub that's part of
// a gift, which channel.subscription.gift already covers).
std::optional<Alert> AlertForNotification(std::string_view subscription_type,
                                          std::string_view event_json);

// What a message from the EventSub WebSocket means for the connection.
struct EventSubMessage {
  enum class Type {
    // Not understood, or a duplicate of one already handled.
    kIgnored,
    // The session is ready; subscribe within 10 seconds (fresh sessions
    // only: subscriptions carry over a reconnect).
    kWelcome,
    kKeepalive,
    // `subscription_type` happened; `text` describes it.
    kNotification,
    // Connect to `reconnect_url` within 30 seconds, then drop this one.
    kReconnect,
    // Twitch cancelled `subscription_type`; `text` is the reason.
    kRevocation,
  };
  Type type = Type::kIgnored;
  std::string session_id;
  std::string reconnect_url;
  std::string subscription_type;
  std::string text;
  // For kNotification, the alert to show, if any.
  std::optional<Alert> alert;
};

// Reads EventSub messages and keeps track of when the connection should be
// considered dead. Owns no socket, so it's easy to test.
class EventSubSession {
 public:
  using Clock = std::chrono::steady_clock;

  // Call when a new connection opens. Duplicate tracking carries over, since
  // Twitch may resend a message on the new connection.
  void Start(Clock::time_point now);

  EventSubMessage OnMessage(std::string_view text, Clock::time_point now);

  // If no message has arrived by then, the connection is dead: reconnect.
  Clock::time_point deadline() const { return deadline_; }

 private:
  bool SeenBefore(const std::string& message_id);

  std::chrono::seconds keepalive_timeout_{0};
  Clock::time_point deadline_{};
  std::deque<std::string> recent_ids_;
  std::unordered_set<std::string> recent_id_set_;
};

}  // namespace boson::twitch

#endif  // BOSON_SRC_TWITCH_EVENTSUB_H_
