// Rollups (SPEC §7): per-sensor summaries at fixed intervals, built from raw
// readings at ingest so counts and extremes stay exact even for lossy sensors.
#pragma once

#include <cstdint>
#include <vector>

#include "point/point.h"

namespace tidemark {

// Interval lengths of the rollup levels: 1 min, 15 min, 4 h, 2 days.
constexpr int64_t kRollupLevelsNs[] = {60LL * 1000000000, 900LL * 1000000000, 14400LL * 1000000000,
                                       172800LL * 1000000000};

struct RollupCell {
  int64_t t_begin = 0;
  uint64_t count = 0, bad = 0;
  Point first, last, min, max;
};

class RollupBuilder {
 public:
  explicit RollupBuilder(int level);
  int level() const { return level_; }
  void add(const Point& p);                              // TM-701
  std::vector<RollupCell> take_sealed();                 // TM-702
  void amend_late(const Point& p, RollupCell& cell);     // TM-705

 private:
  int level_;
};

}  // namespace tidemark
