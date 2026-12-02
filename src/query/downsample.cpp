#include "query/downsample.h"

#include <stdexcept>

namespace tidemark {

int64_t bucket_boundary(int64_t t0, int64_t t1, int width, int i) {
  __int128 span = static_cast<__int128>(t1) - t0;
  return t0 + static_cast<int64_t>(span * i / width);
}

TrendResult reference_downsample(const std::vector<Point>& pts, int64_t t0, int64_t t1, int width) {
  if (width <= 0 || t1 <= t0) throw std::invalid_argument("bad trend window");
  if (static_cast<int64_t>(width) > t1 - t0) throw std::invalid_argument("more pixels than nanoseconds");
  TrendResult r;
  r.buckets.resize(static_cast<size_t>(width));
  for (int i = 0; i < width; ++i) {
    r.buckets[i].t_begin = bucket_boundary(t0, t1, width, i);
    r.buckets[i].t_end = bucket_boundary(t0, t1, width, i + 1);
  }
  int b = 0;
  for (const Point& p : pts) {
    if (p.t < t0) {
      if (p.q != Quality::Bad && p.t >= t0 - kEdgeHorizonNs) r.prev = p;
      continue;
    }
    if (p.t >= t1) {
      if (!r.next && p.q != Quality::Bad && p.t < t1 + kEdgeHorizonNs) r.next = p;
      continue;
    }
    while (p.t >= r.buckets[b].t_end) ++b;
    Bucket& bk = r.buckets[b];
    if (p.q == Quality::Bad) {
      ++bk.bad;
      continue;
    }
    if (bk.count == 0) {
      bk.first = bk.last = bk.min = bk.max = p;
    } else {
      bk.last = p;
      if (p.v < bk.min.v) bk.min = p;
      if (p.v > bk.max.v) bk.max = p;
    }
    ++bk.count;
  }
  return r;
}

}  // namespace tidemark
