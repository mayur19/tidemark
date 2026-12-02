// The storage engine (SPEC §6). One store holds the equipment tree, the
// write-ahead log, sealed segments of column blocks, and the rollup levels.
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "gen/profile.h"
#include "point/point.h"
#include "query/downsample.h"

namespace tidemark {

struct StoreOptions {
  int ingest_threads = 4;
  int64_t group_commit_ns = 200LL * 1000000;  // longest an acknowledgement waits
  size_t memory_limit_bytes = size_t{6} << 30;
};

class Store {
 public:
  // Opens or creates a store directory, recovering from the log if needed.
  static std::unique_ptr<Store> open(const std::string& dir, const StoreOptions& opts);
  virtual ~Store() = default;

  // Registers or updates the equipment tree and each sensor's bound and interpolation.
  virtual void put_tree(const Tree& tree) = 0;

  // Appends readings. Returns once they are durable (group commit).
  virtual void append(const std::vector<SensorPoint>& pts) = 0;

  // Seals open buffers into segments.
  virtual void flush() = 0;

  // Kept points of one sensor in [t0, t1).
  virtual std::vector<Point> raw(uint32_t sensor, int64_t t0, int64_t t1) = 0;

  // Pixel-aware trend answer, matching reference_downsample within the bound.
  virtual TrendResult trend(const TrendQuery& q) = 0;
};

}  // namespace tidemark
