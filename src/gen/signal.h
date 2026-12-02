// Random-access signal generator (SPEC §3.3). Sample k of a sensor depends
// only on (seed, sensor, k), so any window of any sensor can be produced on
// its own and still match a full run.
#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "gen/profile.h"
#include "point/point.h"

namespace tidemark {

enum class EventKind { Drift, Step, Ramp, Flatline, Gap, Uncertain, Bad, Outage };
const char* event_kind_name(EventKind k);

class SignalGen {
 public:
  // Samples are grouped into epochs; each epoch carries one event.
  static constexpr int64_t kEpoch = 4096;

  struct Event {
    EventKind kind = EventKind::Drift;
    int64_t offset = 0;  // first affected sample within the epoch
    int64_t len = 0;     // number of affected samples
  };

  SignalGen(const Sensor& s, uint64_t seed);

  // Sample k (k >= 0), or nothing if the sensor was silent then.
  std::optional<Point> sample(int64_t k) const;

  // Appends every point with t0 <= t < t1, in time order.
  void range(int64_t t0, int64_t t1, std::vector<Point>& out) const;

  Event event(int64_t epoch) const;
  int64_t timestamp(int64_t k) const;
  const Sensor& sensor() const { return s_; }

 private:
  double setpoint(int64_t epoch) const;
  double value(int64_t k, int64_t e, int64_t i, const Event& ev, bool allow_flat) const;
  double counter_value(int64_t k) const;

  Sensor s_;
  uint64_t seed_;
  double span_;
  double daily_amp_ = 0, season_amp_ = 0;
  uint32_t daily_phase_ = 0, season_phase_ = 0;
  uint64_t counter_rate_ = 1;
};

// Deterministic sine of phase/2^32 turns, accurate to about 1e-10. It uses
// only + and *, so it gives identical bits on every machine.
double turn_sin(uint32_t phase);

// Digest over the live window [kLiveStartNs, +live_seconds) of every sensor
// and the last archive_days of every archive sensor. `count` receives the
// number of points hashed.
uint64_t corpus_digest(const Tree& tree, int live_seconds, int archive_days, uint64_t* count);

}  // namespace tidemark
