// Lossy compression at ingest (SPEC §4). The compressor decides which raw
// readings to keep; everything it drops must be recoverable within the
// sensor's bound from the kept points alone.
#pragma once

#include <cstdint>
#include <vector>

#include "gen/profile.h"
#include "point/point.h"

namespace tidemark {

// Longest stretch allowed between two kept points when no gap lies between
// them (the "heartbeat"). It keeps edge lookups and rollup repair local.
constexpr int64_t kMaxHoldNs = 3600LL * 1000000000LL;

struct CompressParams {
  double bound = 0;               // allowed deviation, engineering units
  Interp interp = Interp::Linear; // how values between kept points are read back
  int64_t period_ns = 0;          // nominal period; a gap is > 2 periods
};

// Batch form: returns the kept points in time order.
// Linear sensors use the slope-corridor method (TM-302), step sensors the
// change-band method (TM-303).
std::vector<Point> compress_series(const std::vector<Point>& in, const CompressParams& p);

// Streaming form used by the ingest path: points go in one at a time and kept
// points come out with a bounded delay (TM-304).
class StreamCompressor {
 public:
  explicit StreamCompressor(const CompressParams& p);
  // Feeds one point; appends any points that are now final to `kept`.
  void push(const Point& p, std::vector<Point>& kept);
  // Flushes the pending point (end of stream or shutdown).
  void finish(std::vector<Point>& kept);

 private:
  CompressParams params_;
};

}  // namespace tidemark
