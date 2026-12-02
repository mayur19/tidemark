// tidemarkd: serves the web UI and the HTTP API (SPEC §9).
//
//   tidemarkd --profile dev --web web --port 8470
//
// /api/tree             equipment tree (from the generator until TM-602)
// /api/trend            engine trend answer (TM-1103)
// /api/reference-trend  the reference answer computed from generated data;
//                       a development aid so the chart has something to draw
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "common/args.h"
#include "common/notimpl.h"
#include "gen/profile.h"
#include "gen/signal.h"
#include "query/downsample.h"
#include "server/http.h"

using namespace tidemark;

namespace {

std::string read_file(const std::string& path, bool* ok) {
  std::ifstream f(path, std::ios::binary);
  *ok = static_cast<bool>(f);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

std::string content_type(const std::string& path) {
  auto ends = [&](const char* s) {
    std::string e = s;
    return path.size() >= e.size() && path.compare(path.size() - e.size(), e.size(), e) == 0;
  };
  if (ends(".html")) return "text/html; charset=utf-8";
  if (ends(".js")) return "text/javascript";
  if (ends(".css")) return "text/css";
  return "application/octet-stream";
}

std::string point_json(const Point& p) {
  char buf[96];
  std::snprintf(buf, sizeof buf, "[%lld,%.17g,\"%s\"]", static_cast<long long>(p.t), p.v, quality_name(p.q));
  return buf;
}

std::string trend_json(const TrendResult& r) {
  std::string o = "{\"buckets\":[";
  for (size_t i = 0; i < r.buckets.size(); ++i) {
    const Bucket& b = r.buckets[i];
    if (i) o += ",";
    char head[128];
    std::snprintf(head, sizeof head, "{\"t0\":%lld,\"t1\":%lld,\"count\":%llu,\"bad\":%llu",
                  static_cast<long long>(b.t_begin), static_cast<long long>(b.t_end),
                  static_cast<unsigned long long>(b.count), static_cast<unsigned long long>(b.bad));
    o += head;
    if (b.count > 0)
      o += ",\"first\":" + point_json(b.first) + ",\"last\":" + point_json(b.last) + ",\"min\":" + point_json(b.min) +
           ",\"max\":" + point_json(b.max);
    o += "}";
  }
  o += "]";
  if (r.prev) o += ",\"prev\":" + point_json(*r.prev);
  if (r.next) o += ",\"next\":" + point_json(*r.next);
  return o + "}";
}

http::Response error(int status, const std::string& code, const std::string& msg) {
  return {status, "application/json", "{\"error\":{\"code\":\"" + code + "\",\"message\":\"" + msg + "\"}}"};
}

bool parse_query(const http::Request& req, const Tree& t, TrendQuery* q, std::string* why) {
  try {
    q->sensor = static_cast<uint32_t>(std::stoul(req.query.at("sensor")));
    q->t0 = std::stoll(req.query.at("t0"));
    q->t1 = std::stoll(req.query.at("t1"));
    q->width = std::stoi(req.query.at("width"));
  } catch (const std::exception&) {
    *why = "sensor, t0, t1 and width are required integers";
    return false;
  }
  if (q->sensor >= t.sensors.size()) *why = "no such sensor";
  else if (q->t1 <= q->t0) *why = "t1 must be after t0";
  else if (q->width < 1 || q->width > 8192) *why = "width must be 1..8192";
  else return true;
  return false;
}

}  // namespace

int main(int argc, char** argv) {
  Args args(argc, argv);
  Tree tree;
  try {
    tree = build_tree(profile_by_name(args.get("profile", "dev")));
  } catch (const std::exception& e) {
    std::fprintf(stderr, "tidemarkd: %s\n", e.what());
    return 2;
  }
  const std::string web = args.get("web", "web");
  const std::string tree_body = tree_json(tree);

  http::serve(static_cast<int>(args.num("port", 8470)), [&](const http::Request& req) -> http::Response {
    if (req.path == "/api/tree") return {200, "application/json", tree_body};
    if (req.path == "/api/trend" || req.path == "/api/reference-trend") {
      TrendQuery q;
      std::string why;
      if (!parse_query(req, tree, &q, &why)) return error(400, "BAD_REQUEST", why);
      if (req.path == "/api/trend")
        return error(501, "NOT_IMPLEMENTED", NotImplemented("TM-1103", "trend endpoint backed by the store").what());
      SignalGen g(tree.sensors[q.sensor], tree.profile.seed);
      std::vector<Point> pts;
      g.range(q.t0 - kEdgeHorizonNs, q.t1 + kEdgeHorizonNs, pts);
      return {200, "application/json", trend_json(reference_downsample(pts, q.t0, q.t1, q.width))};
    }
    if (req.path.find("..") != std::string::npos) return error(404, "NOT_FOUND", "not found");
    std::string path = req.path == "/" ? "/index.html" : req.path;
    bool ok = false;
    std::string body = read_file(web + path, &ok);
    if (!ok) return error(404, "NOT_FOUND", "not found");
    return {200, content_type(path), body};
  });
}
