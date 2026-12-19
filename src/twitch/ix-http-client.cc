#include "twitch/ix-http-client.h"

#include <ixwebsocket/IXNetSystem.h>

namespace boson::twitch {
namespace {

constexpr int kConnectTimeoutSeconds = 10;
constexpr int kTransferTimeoutSeconds = 30;

HttpResponse Convert(const ix::HttpResponsePtr& response) {
  HttpResponse result;
  if (response == nullptr) {
    result.error = "no response";
    return result;
  }
  if (response->errorCode != ix::HttpErrorCode::Ok) {
    result.error = response->errorMsg;
    return result;
  }
  result.status = response->statusCode;
  result.body = response->body;
  return result;
}

}  // namespace

IxHttpClient::IxHttpClient() {
  // Needed once on Windows (WSAStartup); harmless elsewhere.
  ix::initNetSystem();
}

ix::HttpRequestArgsPtr IxHttpClient::NewRequest(const HttpHeaders& headers) {
  ix::HttpRequestArgsPtr args = client_.createRequest();
  args->connectTimeout = kConnectTimeoutSeconds;
  args->transferTimeout = kTransferTimeoutSeconds;
  for (const auto& [name, value] : headers) {
    args->extraHeaders[name] = value;
  }
  return args;
}

HttpResponse IxHttpClient::PostForm(const std::string& url,
                                    const std::string& body) {
  ix::HttpRequestArgsPtr args =
      NewRequest({{"Content-Type", "application/x-www-form-urlencoded"}});
  return Convert(client_.post(url, body, args));
}

HttpResponse IxHttpClient::Get(const std::string& url,
                               const HttpHeaders& headers) {
  return Convert(client_.get(url, NewRequest(headers)));
}

}  // namespace boson::twitch
