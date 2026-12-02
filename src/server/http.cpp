#include "server/http.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstdio>
#include <cstring>
#include <stdexcept>

namespace tidemark::http {
namespace {

std::string url_decode(const std::string& s) {
  std::string out;
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '%' && i + 2 < s.size()) {
      out += static_cast<char>(std::stoi(s.substr(i + 1, 2), nullptr, 16));
      i += 2;
    } else if (s[i] == '+') {
      out += ' ';
    } else {
      out += s[i];
    }
  }
  return out;
}

const char* reason(int status) {
  switch (status) {
    case 200: return "OK";
    case 400: return "Bad Request";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    case 501: return "Not Implemented";
    default: return "Error";
  }
}

}  // namespace

bool parse_request_line(const std::string& line, Request* req) {
  size_t a = line.find(' ');
  if (a == std::string::npos) return false;
  size_t b = line.find(' ', a + 1);
  if (b == std::string::npos) return false;
  req->method = line.substr(0, a);
  std::string target = line.substr(a + 1, b - a - 1);
  if (target.empty() || target[0] != '/') return false;
  size_t q = target.find('?');
  req->path = url_decode(target.substr(0, q));
  req->query.clear();
  if (q != std::string::npos) {
    std::string qs = target.substr(q + 1);
    size_t pos = 0;
    while (pos <= qs.size()) {
      size_t amp = qs.find('&', pos);
      if (amp == std::string::npos) amp = qs.size();
      std::string kv = qs.substr(pos, amp - pos);
      size_t eq = kv.find('=');
      if (!kv.empty()) req->query[url_decode(kv.substr(0, eq))] = eq == std::string::npos ? "" : url_decode(kv.substr(eq + 1));
      pos = amp + 1;
    }
  }
  return true;
}

void serve(int port, const Handler& handler) {
  int fd = socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) throw std::runtime_error("socket failed");
  int one = 1;
  setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(static_cast<uint16_t>(port));
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0) throw std::runtime_error("bind failed");
  if (listen(fd, 64) != 0) throw std::runtime_error("listen failed");
  std::printf("listening on http://127.0.0.1:%d\n", port);
  std::fflush(stdout);
  for (;;) {
    int c = accept(fd, nullptr, nullptr);
    if (c < 0) continue;
    std::string in;
    char buf[4096];
    while (in.find("\r\n\r\n") == std::string::npos && in.size() < 65536) {
      ssize_t n = read(c, buf, sizeof buf);
      if (n <= 0) break;
      in.append(buf, static_cast<size_t>(n));
    }
    Response res;
    Request req;
    std::string line = in.substr(0, in.find("\r\n"));
    if (!parse_request_line(line, &req)) {
      res = {400, "application/json", "{\"error\":\"bad request\"}"};
    } else if (req.method != "GET") {
      res = {405, "application/json", "{\"error\":\"use GET\"}"};
    } else {
      try {
        res = handler(req);
      } catch (const std::exception& e) {
        res = {500, "application/json", std::string("{\"error\":\"") + e.what() + "\"}"};
      }
    }
    std::string head = "HTTP/1.1 " + std::to_string(res.status) + " " + reason(res.status) +
                       "\r\nContent-Type: " + res.content_type +
                       "\r\nContent-Length: " + std::to_string(res.body.size()) + "\r\nConnection: close\r\n\r\n";
    std::string out = head + res.body;
    size_t off = 0;
    while (off < out.size()) {
      ssize_t n = write(c, out.data() + off, out.size() - off);
      if (n <= 0) break;
      off += static_cast<size_t>(n);
    }
    close(c);
  }
}

}  // namespace tidemark::http
