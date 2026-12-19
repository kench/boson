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

// The few HTTP calls Twitch sign-in needs. Blocking. An interface so tests
// can script responses without the network.
class HttpClient {
 public:
  virtual ~HttpClient() = default;

  // POSTs `body` as application/x-www-form-urlencoded.
  virtual HttpResponse PostForm(const std::string& url,
                                const std::string& body) = 0;
  virtual HttpResponse Get(const std::string& url,
                           const HttpHeaders& headers) = 0;
};

}  // namespace boson::twitch

#endif  // BOSON_SRC_TWITCH_HTTP_H_
