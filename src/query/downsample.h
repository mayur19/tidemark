// Trend queries: pixel-aware downsampling (SPEC §5).
//
// A query asks for the window [t0, t1) drawn `width` pixels wide. The window
// is split into `width` buckets; bucket i covers
//   [t0 + floor(i*(t1-t0)/width), t0 + floor((i+1)*(t1-t0)/width)).
// For each bucket the answer carries four points (first, last, min, max),
// which is exactly what is needed to draw the line at that width without
// losing a spike. It also carries the nearest good point on either side of
// the window, so the line can be drawn to the edges.
#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "point/point.h"

namespace tidemark {

// How far outside the window the edge points are looked for.
constexpr int64_t kEdgeHorizonNs = 86400LL * 1000000000LL;

struct Bucket {
  int64_t t_begin = 0, t_end = 0;
  uint64_t count = 0;  // points with quality good or uncertain
  uint64_t bad = 0;    // points with quality bad; they never reach the stats
  Point first, last, min, max;  // meaningful only when count > 0
};

struct TrendResult {
  std::vector<Bucket> buckets;
  std::optional<Point> prev, next;
};

struct TrendQuery {
  uint32_t sensor = 0;
  int64_t t0 = 0, t1 = 0;
  int width = 0;
};

// Bucket boundary i for the window, computed in 128-bit arithmetic so that
// ten-year windows at any width cannot overflow.
int64_t bucket_boundary(int64_t t0, int64_t t1, int width, int i);

// The reference: a direct pass over raw points. `pts` must be sorted by time
// and may include points outside the window (used for prev/next). Ties for
// min and max go to the earliest point.
TrendResult reference_downsample(const std::vector<Point>& pts, int64_t t0, int64_t t1, int width);

}  // namespace tidemark
