// Checks that IXWebSocket can make an HTTPS request with certificate
// verification on this platform. Without a token, Twitch's token validation
// endpoint answers 401 with a JSON body, so any other result means TLS,
// certificates or the network are broken.

// Keep assert() active in every build type.
#undef NDEBUG
#include <ixwebsocket/IXHttpClient.h>
#include <ixwebsocket/IXNetSystem.h>

#include <cassert>
#include <cstdio>
#include <nlohmann/json.hpp>

namespace {

constexpr char kValidateUrl[] = "https://id.twitch.tv/oauth2/validate";

}  // namespace

int main() {
  ix::initNetSystem();

  ix::HttpClient client;
  ix::HttpRequestArgsPtr args = client.createRequest();
  args->connectTimeout = 15;
  args->transferTimeout = 30;

  ix::HttpResponsePtr response = client.get(kValidateUrl, args);
  std::printf("GET %s -> status %d, error %d (%s)\n", kValidateUrl,
              response->statusCode, static_cast<int>(response->errorCode),
              response->errorMsg.c_str());
  std::printf("body: %s\n", response->body.c_str());

  assert(response->errorCode == ix::HttpErrorCode::Ok);
  assert(response->statusCode == 401);
  const nlohmann::json body =
      nlohmann::json::parse(response->body, /*cb=*/nullptr,
                            /*allow_exceptions=*/false);
  assert(!body.is_discarded());
  assert(body.contains("status") && body["status"] == 401);

  ix::uninitNetSystem();
  return 0;
}
