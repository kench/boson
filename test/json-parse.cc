// Keep assert() active in every build type.
#undef NDEBUG
#include <cassert>
#include <nlohmann/json.hpp>
using json = nlohmann::json;

int main() {
  // Project code doesn't use exceptions (see CONTRIBUTING.md), so parse
  // without them and check is_discarded() instead.
  json data = json::parse(R"(
  {
  "metadata": {
    "message_id": "96a3f3b5-5dec-4eed-908e-e11ee657416c",
    "message_type": "session_welcome",
    "message_timestamp": "2023-07-19T14:56:51.634234626Z"
  },
  "payload": {
    "session": {
      "id": "AQoQILE98gtqShGmLD7AM6yJThAB",
      "status": "connected",
      "connected_at": "2023-07-19T14:56:51.616329898Z",
      "keepalive_timeout_seconds": 10,
      "reconnect_url": null
    }
  }
}
)",
                          /*cb=*/nullptr, /*allow_exceptions=*/false);
  assert(!data.is_discarded());
  assert(data["metadata"]["message_type"] == "session_welcome");
  return 0;
}