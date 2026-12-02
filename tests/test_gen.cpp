#include <cmath>
#include <fstream>
#include <set>
#include <string>

#include "check.h"
#include "gen/profile.h"
#include "gen/signal.h"

using namespace tidemark;

namespace {

constexpr int64_t kSec = 1000000000LL;
constexpr int64_t kDay = 86400 * kSec;

const Sensor* first_of(const Tree& t, SensorKind k, bool archive) {
  for (const Sensor& s : t.sensors)
    if (s.kind == k && s.archive == archive) return &s;
  return nullptr;
}

}  // namespace

TEST(profiles_have_documented_shapes) {
  Tree dev = build_tree(profile_by_name("dev"));
  CHECK_EQ(dev.sensors.size(), size_t{120});
  CHECK_EQ(dev.archive_sensors().size(), size_t{8});
  Tree ci = build_tree(profile_by_name("ci"));
  CHECK_EQ(ci.sensors.size(), size_t{2000});
  CHECK_EQ(ci.archive_sensors().size(), size_t{80});
  Tree full = build_tree(profile_by_name("full"));
  CHECK_EQ(full.sensors.size(), size_t{200000});
  CHECK_EQ(full.archive_sensors().size(), size_t{2000});
  CHECK(full.live_rate() > 2.0e6);
  std::set<std::string> tags;
  for (const Sensor& s : full.sensors) tags.insert(full.units[s.unit].name + "/" + full.sites[full.units[s.unit].site].name + "/" + s.tag);
  CHECK_EQ(tags.size(), full.sensors.size());
}

TEST(turn_sin_matches_known_values) {
  CHECK_EQ(turn_sin(0), 0.0);
  CHECK(std::fabs(turn_sin(1u << 30) - 1.0) < 1e-9);
  CHECK(std::fabs(turn_sin(1u << 31)) < 1e-9);
  CHECK(std::fabs(turn_sin(3u << 30) + 1.0) < 1e-9);
  for (uint32_t ph = 0; ph < 0xfff00000u; ph += 0x00f00001u)
    CHECK(std::fabs(turn_sin(ph) - std::sin(ph * (6.283185307179586 / 4294967296.0))) < 2e-9);
}

TEST(random_access_matches_sequential) {
  Tree t = build_tree(profile_by_name("dev"));
  for (uint32_t id : {0u, 1u, 15u, 37u, 119u}) {
    SignalGen g(t.sensors[id], t.profile.seed);
    const Sensor& s = t.sensors[id];
    int64_t t0 = s.start_ns + 1000 * s.period_ns + 12345, t1 = t0 + 5000 * s.period_ns;
    std::vector<Point> whole, parts;
    g.range(t0, t1, whole);
    int64_t mid = t0 + (t1 - t0) / 3;
    g.range(t0, mid, parts);
    g.range(mid, t1, parts);
    CHECK_EQ(whole.size(), parts.size());
    bool same = whole.size() == parts.size();
    for (size_t i = 0; same && i < whole.size(); ++i) same = whole[i] == parts[i];
    CHECK(same);
    for (size_t i = 1; i < whole.size(); ++i) CHECK(whole[i - 1].t < whole[i].t);
    SignalGen again(t.sensors[id], t.profile.seed);
    std::vector<Point> third;
    again.range(t0, t1, third);
    CHECK(third == whole);
  }
}

TEST(signals_contain_every_event_kind) {
  Tree t = build_tree(profile_by_name("dev"));
  const Sensor* s = first_of(t, SensorKind::Temperature, true);
  CHECK(s != nullptr);
  if (!s) return;
  SignalGen g(*s, t.profile.seed);
  std::set<EventKind> seen;
  for (int64_t e = 0; e < 1000; ++e) seen.insert(g.event(e).kind);
  CHECK_EQ(seen.size(), size_t{8});

  // One year of archive: gaps, flatlines, uncertain and bad points all show up.
  std::vector<Point> pts;
  g.range(kArchiveStartNs, kArchiveStartNs + 365 * kDay, pts);
  size_t gaps = 0, bad = 0, uncertain = 0, longest_flat = 0, flat = 0;
  for (size_t i = 1; i < pts.size(); ++i) {
    if (pts[i].t - pts[i - 1].t > 2 * s->period_ns) ++gaps;
    if (pts[i].q == Quality::Bad) ++bad;
    if (pts[i].q == Quality::Uncertain) ++uncertain;
    flat = (pts[i].v == pts[i - 1].v && pts[i].q == Quality::Good) ? flat + 1 : 0;
    if (flat > longest_flat) longest_flat = flat;
  }
  CHECK(gaps > 3);
  CHECK(bad > 0);
  CHECK(uncertain > 0);
  CHECK(longest_flat >= 63);
  CHECK(pts.size() > 400000 && pts.size() < 525600);
}

TEST(kind_specific_rules_hold) {
  Tree t = build_tree(profile_by_name("ci"));
  for (SensorKind k : {SensorKind::Status, SensorKind::Valve, SensorKind::Counter}) {
    const Sensor* s = first_of(t, k, false);
    CHECK(s != nullptr);
    if (!s) continue;
    SignalGen g(*s, t.profile.seed);
    std::vector<Point> pts;
    g.range(kLiveStartNs, kLiveStartNs + 2 * kDay, pts);
    CHECK(!pts.empty());
    double prev = -1;
    int wraps = 0;
    for (const Point& p : pts) {
      if (p.q == Quality::Bad) continue;
      if (k == SensorKind::Status) CHECK(p.v == 0.0 || p.v == 1.0);
      if (k == SensorKind::Valve) CHECK(std::fabs(p.v / 0.5 - std::round(p.v / 0.5)) < 1e-9);
      if (k == SensorKind::Counter) {
        CHECK(p.v >= 0 && p.v < 1e7 && p.v == std::floor(p.v));
        if (prev >= 0 && p.v < prev) ++wraps;
        prev = p.v;
      }
    }
    if (k == SensorKind::Counter) CHECK(wraps <= 2);
  }
}

TEST(dev_digest_is_pinned) {
  Tree t = build_tree(profile_by_name("dev"));
  uint64_t n = 0;
  uint64_t d = corpus_digest(t, 60, 30, &n);
  char got[64];
  std::snprintf(got, sizeof got, "%016llx %llu", static_cast<unsigned long long>(d), static_cast<unsigned long long>(n));
  std::ifstream f(std::string(TM_SOURCE_DIR) + "/tests/testdata/dev_digest.txt");
  std::string want;
  std::getline(f, want);
  CHECK_EQ(std::string(got), want);
}
