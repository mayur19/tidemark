#include "gen/signal.h"

#include <cmath>
#include <cstring>

#include "common/hash.h"

namespace tidemark {
namespace {

constexpr uint64_t kSaltSetpoint = 0x7370;
constexpr uint64_t kSaltEvent = 0x6576;
constexpr uint64_t kSaltOffset = 0x6f66;
constexpr uint64_t kSaltLen = 0x6c65;
constexpr uint64_t kSaltNoise = 0x6e6f;
constexpr uint64_t kSaltJitter = 0x6a69;
constexpr uint64_t kSaltPhase = 0x7068;
constexpr uint64_t kSaltCounter = 0x6374;

constexpr int64_t kDayNs = 86400LL * 1000000000LL;
constexpr int64_t kYearNs = 31556952LL * 1000000000LL;  // mean Gregorian year
constexpr double kCounterWrap = 10000000.0;

uint32_t phase_of(int64_t t, int64_t period) {
  int64_t m = t % period;
  if (m < 0) m += period;
  return static_cast<uint32_t>((static_cast<__int128>(m) << 32) / period);
}

// Sum of four uniforms, centred and scaled to unit variance.
double unit_noise(uint64_t h) {
  double s = 0;
  for (int j = 0; j < 4; ++j) s += (static_cast<double>((h >> (16 * j)) & 0xffff) + 0.5) / 65536.0;
  return (s - 2.0) * 1.7320508075688772;
}

int64_t floor_div(int64_t a, int64_t b) {
  int64_t q = a / b;
  if ((a % b != 0) && ((a < 0) != (b < 0))) --q;
  return q;
}

}  // namespace

const char* event_kind_name(EventKind k) {
  switch (k) {
    case EventKind::Drift: return "drift";
    case EventKind::Step: return "step";
    case EventKind::Ramp: return "ramp";
    case EventKind::Flatline: return "flatline";
    case EventKind::Gap: return "gap";
    case EventKind::Uncertain: return "uncertain";
    case EventKind::Bad: return "bad";
    case EventKind::Outage: return "outage";
  }
  return "?";
}

double turn_sin(uint32_t phase) {
  // Reduce to a quarter wave, then a Taylor series in x = f * pi/2.
  uint32_t quadrant = phase >> 30;
  double f = static_cast<double>(phase & 0x3fffffffu) / 1073741824.0;
  if (quadrant == 1 || quadrant == 3) f = 1.0 - f;
  double x = f * 1.5707963267948966;
  double x2 = x * x;
  double s = x * (1.0 - x2 / 6.0 * (1.0 - x2 / 20.0 * (1.0 - x2 / 42.0 * (1.0 - x2 / 72.0 * (1.0 - x2 / 110.0 * (1.0 - x2 / 156.0))))));
  return quadrant >= 2 ? -s : s;
}

SignalGen::SignalGen(const Sensor& s, uint64_t seed) : s_(s), seed_(seed), span_(s.hi - s.lo) {
  if (s.kind == SensorKind::Temperature) {
    daily_amp_ = 0.03 * span_;
    season_amp_ = 0.08 * span_;
  } else if (s.kind == SensorKind::Pressure || s.kind == SensorKind::Flow) {
    daily_amp_ = 0.01 * span_;
  }
  uint64_t h = hash4(seed_, s.id, kSaltPhase, 0);
  daily_phase_ = static_cast<uint32_t>(h);
  season_phase_ = static_cast<uint32_t>(h >> 32);
  counter_rate_ = 1 + hash4(seed_, s.id, kSaltCounter, 0) % 50;
}

SignalGen::Event SignalGen::event(int64_t epoch) const {
  double u = unit01(hash4(seed_, s_.id, static_cast<uint64_t>(epoch), kSaltEvent));
  Event ev;
  if (u < 0.50) ev.kind = EventKind::Drift;
  else if (u < 0.65) ev.kind = EventKind::Step;
  else if (u < 0.80) ev.kind = EventKind::Ramp;
  else if (u < 0.87) ev.kind = EventKind::Flatline;
  else if (u < 0.94) ev.kind = EventKind::Gap;
  else if (u < 0.97) ev.kind = EventKind::Uncertain;
  else if (u < 0.99) ev.kind = EventKind::Bad;
  else ev.kind = EventKind::Outage;
  ev.offset = 32 + static_cast<int64_t>(hash4(seed_, s_.id, static_cast<uint64_t>(epoch), kSaltOffset) % (kEpoch - 1100));
  ev.len = 64 + static_cast<int64_t>(hash4(seed_, s_.id, static_cast<uint64_t>(epoch), kSaltLen) % 960);
  if (ev.kind == EventKind::Outage) {
    ev.offset = 0;
    ev.len = kEpoch;
  }
  return ev;
}

int64_t SignalGen::timestamp(int64_t k) const {
  int64_t jitter_range = s_.period_ns / 8;
  int64_t jitter = static_cast<int64_t>(hash4(seed_, s_.id, static_cast<uint64_t>(k), kSaltJitter) %
                                        static_cast<uint64_t>(jitter_range));
  return s_.start_ns + k * s_.period_ns + jitter;
}

double SignalGen::setpoint(int64_t epoch) const {
  return s_.lo + span_ * (0.2 + 0.6 * unit01(hash4(seed_, s_.id, static_cast<uint64_t>(epoch), kSaltSetpoint)));
}

double SignalGen::counter_value(int64_t k) const {
  uint64_t r = counter_rate_;
  uint64_t total = r * static_cast<uint64_t>(k) + (hash4(seed_, s_.id, static_cast<uint64_t>(k), kSaltNoise) % r) / 2;
  return std::fmod(static_cast<double>(total), kCounterWrap);
}

double SignalGen::value(int64_t k, int64_t e, int64_t i, const Event& ev, bool allow_flat) const {
  if (allow_flat && ev.kind == EventKind::Flatline && i >= ev.offset && i < ev.offset + ev.len) {
    int64_t k0 = e * kEpoch + ev.offset;
    return value(k0, e, ev.offset, ev, false);
  }
  if (s_.kind == SensorKind::Counter) return counter_value(k);

  double a = setpoint(e), b = setpoint(e + 1);
  double base;
  switch (ev.kind) {
    case EventKind::Step:
      base = i < ev.offset ? a : b;
      break;
    case EventKind::Ramp:
      if (i < ev.offset) base = a;
      else if (i < ev.offset + ev.len) base = a + (b - a) * static_cast<double>(i - ev.offset) / static_cast<double>(ev.len);
      else base = b;
      break;
    default:
      base = a + (b - a) * static_cast<double>(i) / static_cast<double>(kEpoch);
  }

  if (s_.kind == SensorKind::Status) return base > s_.lo + 0.5 * span_ ? 1.0 : 0.0;

  double v = base;
  if (daily_amp_ != 0 || season_amp_ != 0) {
    int64_t t = s_.start_ns + k * s_.period_ns;
    v += daily_amp_ * turn_sin(phase_of(t, kDayNs) + daily_phase_);
    v += season_amp_ * turn_sin(phase_of(t, kYearNs) + season_phase_);
  }
  if (s_.noise > 0) v += s_.noise * unit_noise(hash4(seed_, s_.id, static_cast<uint64_t>(k), kSaltNoise));
  if (s_.resolution > 0) v = std::floor(v / s_.resolution + 0.5) * s_.resolution;
  return v;
}

std::optional<Point> SignalGen::sample(int64_t k) const {
  if (k < 0) return std::nullopt;
  int64_t e = k / kEpoch, i = k % kEpoch;
  Event ev = event(e);
  bool inside = i >= ev.offset && i < ev.offset + ev.len;
  if (inside && (ev.kind == EventKind::Gap || ev.kind == EventKind::Outage)) return std::nullopt;
  Point p;
  p.t = timestamp(k);
  if (inside && ev.kind == EventKind::Bad) {
    p.v = 0;
    p.q = Quality::Bad;
    return p;
  }
  p.v = value(k, e, i, ev, true);
  p.q = (inside && ev.kind == EventKind::Uncertain) ? Quality::Uncertain : Quality::Good;
  return p;
}

void SignalGen::range(int64_t t0, int64_t t1, std::vector<Point>& out) const {
  if (t1 <= t0) return;
  int64_t lo = floor_div(t0 - s_.start_ns, s_.period_ns) - 1;
  int64_t hi = floor_div(t1 - s_.start_ns, s_.period_ns) + 1;
  if (lo < 0) lo = 0;
  for (int64_t k = lo; k <= hi; ++k) {
    std::optional<Point> p = sample(k);
    if (p && p->t >= t0 && p->t < t1) out.push_back(*p);
  }
}

uint64_t corpus_digest(const Tree& tree, int live_seconds, int archive_days, uint64_t* count) {
  Fnv64 f;
  uint64_t n = 0;
  std::vector<Point> buf;
  auto absorb = [&](uint32_t id) {
    for (const Point& p : buf) {
      uint64_t bits;
      std::memcpy(&bits, &p.v, 8);
      f.u64(id);
      f.u64(static_cast<uint64_t>(p.t));
      f.u64(bits);
      f.byte(static_cast<uint8_t>(p.q));
      ++n;
    }
  };
  for (const Sensor& s : tree.sensors) {
    SignalGen g(s, tree.profile.seed);
    buf.clear();
    g.range(kLiveStartNs, kLiveStartNs + static_cast<int64_t>(live_seconds) * 1000000000LL, buf);
    absorb(s.id);
  }
  for (const Sensor& s : tree.sensors) {
    if (!s.archive) continue;
    SignalGen g(s, tree.profile.seed);
    buf.clear();
    g.range(kLiveStartNs - static_cast<int64_t>(archive_days) * kDayNs, kLiveStartNs, buf);
    absorb(s.id);
  }
  if (count) *count = n;
  return f.h;
}

}  // namespace tidemark
