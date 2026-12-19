#ifndef BOSON_SRC_TWITCH_HTTP_H_
#define BOSON_SRC_TWITCH_HTTP_H_

#include <string>
#include <utility>
#include <vector>

namespace boson::twitch {

using HttpHeaders = std::vector<std::pair<std::string, std::string>>;

struct HttpResponse {
  // HTTP status code, or 0 if the request failed before a response arrived
  // (DNS, TLS, timeout, ...). `error` describes such failures.
  int status = 0;
  std::string body;
  std::string error;
};

// The few HTTP calls the Twitch code needs. Blocking. An interface so tests
// can script responses without the network.
class HttpClient {
 public:
  virtual ~HttpClient() = default;

  // `headers` should include Content-Type.
  virtual HttpResponse Post(const std::string& url, const std::string& body,
                            const HttpHeaders& headers) = 0;
  virtual HttpResponse Get(const std::string& url,
                           const HttpHeaders& headers) = 0;

  // POSTs `body` as application/x-www-form-urlencoded.
  HttpResponse PostForm(const std::string& url, const std::string& body) {
    return Post(url, body,
                {{"Content-Type", "application/x-www-form-urlencoded"}});
  }
};

}  // namespace boson::twitch

#endif  // BOSON_SRC_TWITCH_HTTP_H_
