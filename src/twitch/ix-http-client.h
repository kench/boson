#ifndef BOSON_SRC_TWITCH_IX_HTTP_CLIENT_H_
#define BOSON_SRC_TWITCH_IX_HTTP_CLIENT_H_

#include <ixwebsocket/IXHttpClient.h>

#include <string>

#include "twitch/http.h"

namespace boson::twitch {

// HttpClient backed by IXWebSocket's blocking HTTP client, so HTTPS and the
// EventSub WebSocket share one TLS setup.
class IxHttpClient : public HttpClient {
 public:
  IxHttpClient();

  HttpResponse Post(const std::string& url, const std::string& body,
                    const HttpHeaders& headers) override;
  HttpResponse Get(const std::string& url, const HttpHeaders& headers) override;

 private:
  ix::HttpRequestArgsPtr NewRequest(const HttpHeaders& headers);

  ix::HttpClient client_;
};

}  // namespace boson::twitch

#endif  // BOSON_SRC_TWITCH_IX_HTTP_CLIENT_H_
