// A deliberately small HTTP/1.1 server for the local UI: one request per
// connection, GET only, loopback only.
#pragma once

#include <functional>
#include <map>
#include <string>

namespace tidemark::http {

struct Request {
  std::string method;
  std::string path;
  std::map<std::string, std::string> query;
};

struct Response {
  int status = 200;
  std::string content_type = "application/json";
  std::string body;
};

using Handler = std::function<Response(const Request&)>;

// Parses "GET /path?a=1&b=2 HTTP/1.1". Returns false on anything else.
bool parse_request_line(const std::string& line, Request* req);

// Blocks forever serving 127.0.0.1:port.
void serve(int port, const Handler& handler);

}  // namespace tidemark::http
