#include "twitch/eventsub.h"

#include <nlohmann/json.hpp>

#include "twitch/auth.h"

namespace boson::twitch {
namespace {

using json = nlohmann::json;

// Time allowed for the welcome message after connecting.
constexpr std::chrono::seconds kWelcomeTimeout{15};
// Twitch's keepalive interval is exact; allow for network delay.
constexpr std::chrono::seconds kKeepaliveSlack{5};
// How many message IDs to remember for spotting duplicates.
constexpr std::size_t kRecentIdLimit = 256;

std::string GetString(const json& object, const char* key) {
  if (!object.is_object()) {
    return {};
  }
  const auto it = object.find(key);
  return it != object.end() && it->is_string() ? it->get<std::string>()
                                               : std::string();
}

const json& GetObject(const json& object, const char* key) {
  static const json kEmpty = json::object();
  if (!object.is_object()) {
    return kEmpty;
  }
  const auto it = object.find(key);
  return it != object.end() && it->is_object() ? *it : kEmpty;
}

}  // namespace

std::string SubscriptionRequestBody(const SubscriptionType& type,
                                    const std::string& broadcaster_user_id,
                                    const std::string& session_id) {
  const json body = {
      {"type", type.type},
      {"version", type.version},
      {"condition", {{"broadcaster_user_id", broadcaster_user_id}}},
      {"transport", {{"method", "websocket"}, {"session_id", session_id}}},
  };
  return body.dump();
}

std::vector<std::string> SubscribeToChannel(HttpClient& http,
                                            const std::string& client_id,
                                            const std::string& access_token,
                                            const std::string& user_id,
                                            const std::string& session_id) {
  const HttpHeaders headers = {
      {"Authorization", "Bearer " + access_token},
      {"Client-Id", client_id},
      {"Content-Type", "application/json"},
  };
  std::vector<std::string> problems;
  for (const SubscriptionType& type : kChannelSubscriptions) {
    const HttpResponse response =
        http.Post(kEventSubSubscriptionsUrl,
                  SubscriptionRequestBody(type, user_id, session_id), headers);
    // 202 Accepted; 409 Conflict means it already exists.
    if (response.status == 202 || response.status == 409) {
      continue;
    }
    std::string problem = std::string("Couldn't subscribe to ") + type.type;
    if (response.status == 0) {
      problem += " (network error: " + response.error + ")";
    } else {
      const std::optional<std::string> message =
          ParseErrorMessage(response.body);
      problem += " (HTTP " + std::to_string(response.status) +
                 (message ? ": " + *message : "") + ")";
    }
    problems.push_back(problem);
  }
  return problems;
}

std::string DescribeCloseCode(int code) {
  switch (code) {
    case 1000:
      return "closed normally";
    case 4000:
      return "Twitch server error";
    case 4001:
      return "the app sent Twitch a message, which isn't allowed";
    case 4002:
      return "the app didn't answer Twitch's ping";
    case 4003:
      return "no subscription was made in time";
    case 4004:
      return "the reconnect took too long";
    case 4005:
      return "network timeout";
    case 4006:
      return "network error";
    case 4007:
      return "the reconnect URL was invalid";
    default:
      return "close code " + std::to_string(code);
  }
}

std::string DescribeNotification(std::string_view subscription_type,
                                 std::string_view event_json) {
  const json event = json::parse(event_json, nullptr, false);
  std::string name = GetString(event, "broadcaster_user_name");
  if (name.empty()) {
    name = GetString(event, "broadcaster_user_login");
  }
  if (name.empty()) {
    name = "Your channel";  // Subscriptions are for the user's channel.
  }
  if (subscription_type == "stream.online") {
    return name + " went live";
  }
  if (subscription_type == "channel.update") {
    return name + " updated the stream: title \"" + GetString(event, "title") +
           "\", category \"" + GetString(event, "category_name") + "\"";
  }
  return name + ": " + std::string(subscription_type) + " event";
}

void EventSubSession::Start(Clock::time_point now) {
  keepalive_timeout_ = std::chrono::seconds(0);
  deadline_ = now + kWelcomeTimeout;
}

EventSubMessage EventSubSession::OnMessage(std::string_view text,
                                           Clock::time_point now) {
  EventSubMessage result;
  const json message = json::parse(text, nullptr, false);
  const json& metadata = GetObject(message, "metadata");
  const json& payload = GetObject(message, "payload");
  const std::string message_type = GetString(metadata, "message_type");
  const std::string message_id = GetString(metadata, "message_id");
  if (message_type.empty() || message_id.empty()) {
    return result;
  }

  // Any message shows the connection is alive, duplicates included.
  if (keepalive_timeout_.count() > 0) {
    deadline_ = now + keepalive_timeout_ + kKeepaliveSlack;
  }
  if (SeenBefore(message_id)) {
    return result;
  }

  const json& session = GetObject(payload, "session");
  if (message_type == "session_welcome") {
    result.session_id = GetString(session, "id");
    const auto timeout = session.find("keepalive_timeout_seconds");
    if (result.session_id.empty() || timeout == session.end() ||
        !timeout->is_number_integer() || timeout->get<int>() <= 0) {
      return result;
    }
    keepalive_timeout_ = std::chrono::seconds(timeout->get<int>());
    deadline_ = now + keepalive_timeout_ + kKeepaliveSlack;
    result.type = EventSubMessage::Type::kWelcome;
  } else if (message_type == "session_keepalive") {
    result.type = EventSubMessage::Type::kKeepalive;
  } else if (message_type == "notification") {
    result.subscription_type = GetString(metadata, "subscription_type");
    const auto event = payload.find("event");
    result.text = DescribeNotification(
        result.subscription_type,
        event != payload.end() ? event->dump() : std::string("{}"));
    result.type = EventSubMessage::Type::kNotification;
  } else if (message_type == "session_reconnect") {
    result.reconnect_url = GetString(session, "reconnect_url");
    if (result.reconnect_url.empty()) {
      return result;
    }
    result.type = EventSubMessage::Type::kReconnect;
  } else if (message_type == "revocation") {
    const json& subscription = GetObject(payload, "subscription");
    result.subscription_type = GetString(subscription, "type");
    result.text = GetString(subscription, "status");
    result.type = EventSubMessage::Type::kRevocation;
  }
  return result;
}

bool EventSubSession::SeenBefore(const std::string& message_id) {
  if (!recent_id_set_.insert(message_id).second) {
    return true;
  }
  recent_ids_.push_back(message_id);
  if (recent_ids_.size() > kRecentIdLimit) {
    recent_id_set_.erase(recent_ids_.front());
    recent_ids_.pop_front();
  }
  return false;
}

}  // namespace boson::twitch
