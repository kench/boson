// Tests for EventSub message handling, subscriptions and descriptions.

// Keep assert() active in every build type.
#undef NDEBUG
#include <cassert>
#include <chrono>
#include <cstdio>
#include <deque>
#include <iterator>
#include <string>
#include <vector>

#include "twitch/eventsub.h"
#include "twitch/http.h"

namespace {

using boson::twitch::EventSubMessage;
using boson::twitch::EventSubSession;
using boson::twitch::HttpHeaders;
using boson::twitch::HttpResponse;
using Type = EventSubMessage::Type;
using std::chrono::seconds;

// Messages modelled on the examples in Twitch's EventSub docs.
std::string Welcome(const std::string& id, int keepalive_seconds) {
  return R"({"metadata": {"message_id": ")" + id +
         R"(", "message_type": "session_welcome",
             "message_timestamp": "2026-12-19T22:00:00.000Z"},
             "payload": {"session": {"id": "AQoQexAWVYKSTIu4ec_2VAxyuhAB",
               "status": "connected", "connected_at": "2026-12-19T22:00:00Z",
               "keepalive_timeout_seconds": )" +
         std::to_string(keepalive_seconds) + R"(,
               "reconnect_url": null}}})";
}

std::string Keepalive(const std::string& id) {
  return R"({"metadata": {"message_id": ")" + id +
         R"(", "message_type": "session_keepalive",
             "message_timestamp": "2026-12-19T22:00:10.000Z"},
             "payload": {}})";
}

constexpr char kStreamOnline[] = R"({
  "metadata": {"message_id": "n1", "message_type": "notification",
               "message_timestamp": "2026-12-19T22:01:00.000Z",
               "subscription_type": "stream.online",
               "subscription_version": "1"},
  "payload": {
    "subscription": {"id": "s1", "status": "enabled", "type": "stream.online",
                     "version": "1", "cost": 0,
                     "condition": {"broadcaster_user_id": "70376773"},
                     "transport": {"method": "websocket", "session_id": "x"},
                     "created_at": "2026-12-19T22:00:01Z"},
    "event": {"id": "9001", "broadcaster_user_id": "70376773",
              "broadcaster_user_login": "kenley",
              "broadcaster_user_name": "Kenley", "type": "live",
              "started_at": "2026-12-19T22:00:59Z"}}})";

constexpr char kChannelUpdate[] = R"({
  "metadata": {"message_id": "n2", "message_type": "notification",
               "message_timestamp": "2026-12-19T22:02:00.000Z",
               "subscription_type": "channel.update",
               "subscription_version": "2"},
  "payload": {
    "subscription": {"id": "s2", "type": "channel.update", "version": "2"},
    "event": {"broadcaster_user_id": "70376773",
              "broadcaster_user_login": "kenley",
              "broadcaster_user_name": "Kenley", "title": "Building Boson",
              "language": "en", "category_id": "1469308723",
              "category_name": "Software and Game Development",
              "content_classification_labels": []}}})";

constexpr char kReconnect[] = R"({
  "metadata": {"message_id": "r1", "message_type": "session_reconnect",
               "message_timestamp": "2026-12-19T22:03:00.000Z"},
  "payload": {"session": {"id": "AQoQexAWVYKSTIu4ec_2VAxyuhAB",
    "status": "reconnecting", "keepalive_timeout_seconds": null,
    "reconnect_url": "wss://eventsub.wss.twitch.tv?...",
    "connected_at": "2026-12-19T22:00:00Z"}}})";

constexpr char kRevocation[] = R"({
  "metadata": {"message_id": "v1", "message_type": "revocation",
               "message_timestamp": "2026-12-19T22:04:00.000Z",
               "subscription_type": "channel.update",
               "subscription_version": "2"},
  "payload": {"subscription": {"id": "s2",
    "status": "authorization_revoked", "type": "channel.update",
    "version": "2"}}})";

// Plays back scripted responses and records every request.
class FakeHttpClient : public boson::twitch::HttpClient {
 public:
  struct Request {
    std::string url;
    std::string body;
    HttpHeaders headers;
  };

  void Add(int status, std::string body) {
    responses_.push_back({status, std::move(body), status == 0 ? "down" : ""});
  }
  HttpResponse Post(const std::string& url, const std::string& body,
                    const HttpHeaders& headers) override {
    requests.push_back({url, body, headers});
    assert(!responses_.empty() && "unexpected HTTP request");
    HttpResponse response = responses_.front();
    responses_.pop_front();
    return response;
  }
  HttpResponse Get(const std::string&, const HttpHeaders&) override {
    assert(false && "unexpected GET");
    return {};
  }

  std::vector<Request> requests;

 private:
  std::deque<HttpResponse> responses_;
};

void TestSessionMessages() {
  EventSubSession session;
  const auto start = EventSubSession::Clock::time_point{} + seconds(1000);
  session.Start(start);
  // Waits 15 s for the welcome.
  assert(session.deadline() == start + seconds(15));

  EventSubMessage message = session.OnMessage(Welcome("w1", 30), start);
  assert(message.type == Type::kWelcome);
  assert(message.session_id == "AQoQexAWVYKSTIu4ec_2VAxyuhAB");
  // Keepalive timeout plus 5 s of slack.
  assert(session.deadline() == start + seconds(35));

  message = session.OnMessage(Keepalive("k1"), start + seconds(30));
  assert(message.type == Type::kKeepalive);
  assert(session.deadline() == start + seconds(65));

  message = session.OnMessage(kStreamOnline, start + seconds(40));
  assert(message.type == Type::kNotification);
  assert(message.subscription_type == "stream.online");
  assert(message.text == "Kenley went live");
  assert(session.deadline() == start + seconds(75));

  // A resent message is ignored but still shows the connection is alive.
  message = session.OnMessage(kStreamOnline, start + seconds(50));
  assert(message.type == Type::kIgnored);
  assert(session.deadline() == start + seconds(85));

  message = session.OnMessage(kChannelUpdate, start + seconds(51));
  assert(message.type == Type::kNotification);
  assert(message.text ==
         "Kenley updated the stream: title \"Building Boson\", category "
         "\"Software and Game Development\"");

  message = session.OnMessage(kReconnect, start + seconds(52));
  assert(message.type == Type::kReconnect);
  assert(message.reconnect_url == "wss://eventsub.wss.twitch.tv?...");

  message = session.OnMessage(kRevocation, start + seconds(53));
  assert(message.type == Type::kRevocation);
  assert(message.subscription_type == "channel.update");
  assert(message.text == "authorization_revoked");

  // A new connection waits for its welcome again; duplicates are still
  // spotted across connections.
  session.Start(start + seconds(60));
  assert(session.deadline() == start + seconds(75));
  assert(session.OnMessage(kChannelUpdate, start + seconds(61)).type ==
         Type::kIgnored);
  assert(session.OnMessage(Welcome("w2", 10), start + seconds(61)).type ==
         Type::kWelcome);
  assert(session.deadline() == start + seconds(76));
}

void TestBadMessages() {
  EventSubSession session;
  const auto now = EventSubSession::Clock::time_point{};
  session.Start(now);
  assert(session.OnMessage("not json", now).type == Type::kIgnored);
  assert(session.OnMessage("[]", now).type == Type::kIgnored);
  assert(session.OnMessage(R"({"metadata": {}})", now).type == Type::kIgnored);
  assert(session
             .OnMessage(
                 R"({"metadata": {"message_id": "u1",
                                     "message_type": "something_new"}})",
                 now)
             .type == Type::kIgnored);
  // A welcome without a usable keepalive timeout isn't trusted.
  assert(session.OnMessage(Welcome("w1", 0), now).type == Type::kIgnored);
  assert(session.deadline() == now + seconds(15));
  // A reconnect without a URL is ignored.
  assert(session
             .OnMessage(
                 R"({"metadata": {"message_id": "r9",
                                     "message_type": "session_reconnect"},
                        "payload": {"session": {"reconnect_url": null}}})",
                 now)
             .type == Type::kIgnored);
}

void TestDuplicateMemoryIsBounded() {
  EventSubSession session;
  const auto now = EventSubSession::Clock::time_point{};
  session.Start(now);
  for (int i = 0; i < 300; ++i) {
    assert(session.OnMessage(Keepalive("k" + std::to_string(i)), now).type ==
           Type::kKeepalive);
  }
  // The newest are remembered; the oldest have been forgotten.
  assert(session.OnMessage(Keepalive("k299"), now).type == Type::kIgnored);
  assert(session.OnMessage(Keepalive("k0"), now).type == Type::kKeepalive);
}

void TestSubscriptionRequestBody() {
  using boson::twitch::SubscriptionCondition;
  using boson::twitch::SubscriptionRequestBody;
  assert(SubscriptionRequestBody({"channel.update", "2"}, "70376773",
                                 "session-1") ==
         R"({"condition":{"broadcaster_user_id":"70376773"},)"
         R"("transport":{"method":"websocket","session_id":"session-1"},)"
         R"("type":"channel.update","version":"2"})");
  assert(
      SubscriptionRequestBody({"channel.follow", "2",
                               SubscriptionCondition::kBroadcasterAndModerator},
                              "1", "s") ==
      R"({"condition":{"broadcaster_user_id":"1","moderator_user_id":"1"},)"
      R"("transport":{"method":"websocket","session_id":"s"},)"
      R"("type":"channel.follow","version":"2"})");
  assert(SubscriptionRequestBody(
             {"channel.raid", "1", SubscriptionCondition::kToBroadcaster}, "1",
             "s") == R"({"condition":{"to_broadcaster_user_id":"1"},)"
                     R"("transport":{"method":"websocket","session_id":"s"},)"
                     R"("type":"channel.raid","version":"1"})");
}

void TestSubscribeToChannel() {
  constexpr std::size_t kCount =
      std::size(boson::twitch::kChannelSubscriptions);
  FakeHttpClient http;
  http.Add(202, R"({"data": [{"id": "s1", "status": "enabled"}]})");
  http.Add(409, R"({"error": "Conflict", "status": 409,
                    "message": "subscription already exists"})");
  for (std::size_t i = 2; i < kCount; ++i) {
    http.Add(202, "{}");
  }
  std::vector<std::string> problems = boson::twitch::SubscribeToChannel(
      http, "client", "token", "70376773", "session-1");
  assert(problems.empty());
  assert(http.requests.size() == kCount);
  assert(http.requests[0].url == boson::twitch::kEventSubSubscriptionsUrl);
  for (std::size_t i = 0; i < kCount; ++i) {
    const std::string type = std::string(R"("type":")") +
                             boson::twitch::kChannelSubscriptions[i].type +
                             "\"";
    assert(http.requests[i].body.find(type) != std::string::npos);
  }
  assert((http.requests[0].headers ==
          HttpHeaders{{"Authorization", "Bearer token"},
                      {"Client-Id", "client"},
                      {"Content-Type", "application/json"}}));

  http.requests.clear();
  http.Add(401, R"({"error": "Unauthorized", "status": 401,
                    "message": "Invalid OAuth token"})");
  http.Add(0, "");
  http.Add(403, R"({"error": "Forbidden", "status": 403,
                    "message": "subscription missing proper authorization"})");
  for (std::size_t i = 3; i < kCount; ++i) {
    http.Add(202, "{}");
  }
  problems = boson::twitch::SubscribeToChannel(http, "client", "token",
                                               "70376773", "session-1");
  assert(problems.size() == 3);
  assert(problems[0] ==
         "Couldn't subscribe to stream.online (HTTP 401: Invalid OAuth token)");
  assert(problems[1] ==
         "Couldn't subscribe to channel.update (network error: down)");
  assert(problems[2] ==
         "Couldn't subscribe to channel.follow (HTTP 403: subscription "
         "missing proper authorization)");
}

void TestDescriptions() {
  using boson::twitch::DescribeCloseCode;
  using boson::twitch::DescribeNotification;
  assert(DescribeCloseCode(4003) == "no subscription was made in time");
  assert(DescribeCloseCode(1006) == "close code 1006");
  assert(DescribeNotification("stream.online",
                              R"({"broadcaster_user_login": "kenley"})") ==
         "kenley went live");
  assert(DescribeNotification("channel.ban", R"({})") ==
         "Your channel: channel.ban event");
  // Event examples from Twitch's EventSub reference.
  assert(DescribeNotification("channel.follow",
                              R"({"user_id": "1234", "user_login": "cool_user",
                                  "user_name": "Cool_User"})") ==
         "Cool_User followed");
  assert(DescribeNotification("channel.follow", R"({"user_login": "x"})") ==
         "x followed");
  assert(DescribeNotification("channel.subscribe",
                              R"({"user_name": "Cool_User", "tier": "1000",
                                  "is_gift": false})") ==
         "Cool_User subscribed at Tier 1");
  assert(DescribeNotification("channel.subscribe",
                              R"({"user_name": "Cool_User", "tier": "2000",
                                  "is_gift": true})") ==
         "Cool_User received a gifted Tier 2 sub");
  assert(DescribeNotification("channel.subscription.gift",
                              R"({"user_name": "Cool_User", "total": 2,
                                  "tier": "1000", "is_anonymous": false})") ==
         "Cool_User gifted 2 Tier 1 subs");
  assert(DescribeNotification("channel.subscription.gift",
                              R"({"user_name": null, "total": 1,
                                  "tier": "3000", "is_anonymous": true})") ==
         "Anonymous gifted 1 Tier 3 sub");
  assert(DescribeNotification("channel.subscription.message",
                              R"({"user_name": "Cool_User", "tier": "1000",
                 "message": {"text": "Love the stream! FevziGG",
                             "emotes": [{"begin": 23, "end": 30,
                                         "id": "302976485"}]},
                 "cumulative_months": 15, "streak_months": 1,
                 "duration_months": 6})") ==
         "Cool_User resubscribed at Tier 1 for 15 months: Love the stream! "
         "FevziGG");
  assert(DescribeNotification("channel.subscription.message",
                              R"({"user_name": "A", "tier": "1000",
                                  "message": {"text": ""},
                                  "cumulative_months": 1})") ==
         "A resubscribed at Tier 1 for 1 month");
  assert(DescribeNotification("channel.cheer",
                              R"({"is_anonymous": false,
                                  "user_name": "Cool_User",
                                  "message": "pogchamp", "bits": 1000})") ==
         "Cool_User cheered 1000 bits: pogchamp");
  assert(DescribeNotification("channel.cheer",
                              R"({"is_anonymous": true, "user_name": null,
                                  "message": "", "bits": 1})") ==
         "Anonymous cheered 1 bit");
  assert(DescribeNotification("channel.raid",
                              R"({"from_broadcaster_user_name": "TestRaider",
                                  "to_broadcaster_user_name": "Kenley",
                                  "viewers": 9001})") ==
         "TestRaider raided with 9001 viewers");
  assert(DescribeNotification("stream.online", "not json") ==
         "Your channel went live");
}

void TestAlerts() {
  using boson::twitch::AlertForNotification;
  const auto alert = [](const char* type, const char* json) {
    return AlertForNotification(type, json);
  };
  assert(!alert("stream.online", R"({"broadcaster_user_name": "Kenley"})"));
  assert(!alert("channel.update", R"({"title": "x"})"));
  assert(!alert("channel.ban", "{}"));
  assert((alert("channel.follow", R"({"user_name": "Cool_User"})") ==
          Alert{"Cool_User followed!", ""}));
  assert((alert("channel.subscribe",
                R"({"user_name": "Cool_User", "tier": "3000",
                    "is_gift": false})") ==
          Alert{"Cool_User subscribed!", "Tier 3"}));
  // Gifted subs are shown once, by the gift event.
  assert(!alert("channel.subscribe",
                R"({"user_name": "Cool_User", "is_gift": true})"));
  assert((alert("channel.subscription.gift",
                R"({"user_name": null, "is_anonymous": true, "total": 5,
                    "tier": "1000"})") ==
          Alert{"Anonymous gifted 5 subs!", "Tier 1"}));
  assert((alert("channel.subscription.message",
                R"({"user_name": "Cool_User", "cumulative_months": 15,
                    "message": {"text": "Love the stream!"}})") ==
          Alert{"Cool_User resubscribed for 15 months!", "Love the stream!"}));
  assert((alert("channel.cheer",
                R"({"user_name": "Cool_User", "bits": 1,
                    "message": "pogchamp"})") ==
          Alert{"Cool_User cheered 1 bit!", "pogchamp"}));
  assert((alert("channel.raid",
                R"({"from_broadcaster_user_name": "TestRaider",
                    "viewers": 9001})") ==
          Alert{"TestRaider is raiding!", "with 9001 viewers"}));

  // OnMessage attaches the alert to the notification.
  EventSubSession session;
  const auto now = EventSubSession::Clock::time_point{};
  session.Start(now);
  const EventSubMessage online = session.OnMessage(kStreamOnline, now);
  assert(online.type == Type::kNotification && !online.alert);
  const EventSubMessage update = session.OnMessage(kChannelUpdate, now);
  assert(update.type == Type::kNotification && !update.alert);
  const EventSubMessage raid = session.OnMessage(
      R"({"metadata": {"message_id": "n9", "message_type": "notification",
                       "subscription_type": "channel.raid"},
          "payload": {"event": {"from_broadcaster_user_name": "R",
                                "viewers": 1}}})",
      now);
  assert(raid.type == Type::kNotification);
  assert((raid.alert == Alert{"R is raiding!", "with 1 viewer"}));
}

}  // namespace

int main() {
  TestSessionMessages();
  TestBadMessages();
  TestDuplicateMemoryIsBounded();
  TestSubscriptionRequestBody();
  TestSubscribeToChannel();
  TestDescriptions();
  TestAlerts();
  std::puts("twitch-eventsub: all tests passed");
  return 0;
}
