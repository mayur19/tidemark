#include "query/compare.h"

#include <cmath>
#include <sstream>
#include <tuple>

namespace tidemark {
namespace {

std::string describe(const Point& p) {
  std::ostringstream o;
  o.precision(17);
  o << "(" << p.t << ", " << p.v << ", " << quality_name(p.q) << ")";
  return o.str();
}

std::optional<std::string> point_diff(const char* what, int i, const Point& r, const Point& g,
                                      const Bucket& b, double bound) {
  bool same = bound == 0 ? r == g
                         : (std::fabs(r.v - g.v) <= bound * (1 + 1e-12) && g.t >= b.t_begin && g.t < b.t_end);
  if (same) return std::nullopt;
  std::ostringstream o;
  o << "bucket " << i << " " << what << ": want " << describe(r) << " got " << describe(g);
  return o.str();
}

}  // namespace

std::optional<std::string> compare_trend(const TrendResult& ref, const TrendResult& got, double bound) {
  if (ref.buckets.size() != got.buckets.size())
    return "bucket count " + std::to_string(got.buckets.size()) + ", want " + std::to_string(ref.buckets.size());
  for (size_t i = 0; i < ref.buckets.size(); ++i) {
    const Bucket& r = ref.buckets[i];
    const Bucket& g = got.buckets[i];
    int ii = static_cast<int>(i);
    if (r.t_begin != g.t_begin || r.t_end != g.t_end) return "bucket " + std::to_string(i) + " boundaries differ";
    if (r.count != g.count || r.bad != g.bad)
      return "bucket " + std::to_string(i) + " count " + std::to_string(g.count) + "/" + std::to_string(g.bad) +
             ", want " + std::to_string(r.count) + "/" + std::to_string(r.bad);
    if (r.count == 0) continue;
    for (auto [name, rp, gp] : {std::tuple{"first", &r.first, &g.first}, std::tuple{"last", &r.last, &g.last},
                                std::tuple{"min", &r.min, &g.min}, std::tuple{"max", &r.max, &g.max}})
      if (auto d = point_diff(name, ii, *rp, *gp, r, bound)) return d;
  }
  auto edge = [&](const char* name, const std::optional<Point>& r, const std::optional<Point>& g) -> std::optional<std::string> {
    if (r.has_value() != g.has_value()) return std::string(name) + " presence differs";
    if (!r) return std::nullopt;
    bool same = bound == 0 ? *r == *g : std::fabs(r->v - g->v) <= bound * (1 + 1e-12);
    if (!same) return std::string(name) + ": want " + describe(*r) + " got " + describe(*g);
    return std::nullopt;
  };
  if (auto d = edge("prev", ref.prev, got.prev)) return d;
  return edge("next", ref.next, got.next);
}

}  // namespace tidemark
