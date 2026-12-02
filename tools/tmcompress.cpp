// tmcompress: the compression suite (SPEC §4.3).
//
// 48 cases: every sensor kind, a live window and an archive window, and three
// bound settings. A case passes only if the checker accepts the compressor's
// output. The aggregate compression ratio is reported for passing cases.
//
//   tmcompress --profile dev [--self-check]
//
// --self-check swaps in a compressor that keeps every point; it must pass all
// cases with ratio 1.0 and proves the harness itself is sound.
#include <chrono>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include "common/args.h"
#include "common/notimpl.h"
#include "compress/check.h"
#include "compress/compress.h"
#include "gen/profile.h"
#include "gen/signal.h"

using namespace tidemark;

namespace {

constexpr int64_t kHour = 3600LL * 1000000000LL;
constexpr int64_t kDay = 24 * kHour;

struct Case {
  std::string id;
  Sensor sensor;
  int64_t t0, t1;
  double bound;
  const char* window;
};

std::vector<Case> build_cases(const Tree& t) {
  const SensorKind kinds[] = {SensorKind::Temperature, SensorKind::Pressure, SensorKind::Flow,
                              SensorKind::Level,       SensorKind::Vibration, SensorKind::Valve,
                              SensorKind::Counter,     SensorKind::Status};
  const double factors[] = {0.5, 1.0, 2.0};
  std::vector<Case> cases;
  int n = 0;
  for (SensorKind k : kinds) {
    const Sensor* live = nullptr;
    for (const Sensor& s : t.sensors)
      if (s.kind == k && !s.archive) {
        live = &s;
        break;
      }
    if (!live) continue;
    for (int w = 0; w < 2; ++w) {
      Sensor s = *live;
      int64_t t0, t1;
      if (w == 0) {
        t0 = kLiveStartNs;
        t1 = t0 + 6 * kHour;
      } else {
        // Same sensor recorded once a minute; a 30-day slice of the archive.
        s.period_ns = kArchivePeriodNs;
        s.start_ns = kArchiveStartNs;
        t0 = kArchiveStartNs + (37 + 101 * static_cast<int64_t>(k)) * kDay;
        t1 = t0 + 30 * kDay;
      }
      for (int f = 0; f < 3; ++f) {
        char id[8];
        std::snprintf(id, sizeof id, "C%02d", ++n);
        double bound = s.bound * factors[f];
        cases.push_back({id, s, t0 + f * kHour, t1 + f * kHour, bound, w == 0 ? "live 6 h" : "archive 30 d"});
      }
    }
  }
  return cases;
}

}  // namespace

int main(int argc, char** argv) {
  Args args(argc, argv);
  bool self_check = args.has("self-check");
  Tree t;
  try {
    t = build_tree(profile_by_name(args.get("profile", "dev")));
  } catch (const std::exception& e) {
    std::fprintf(stderr, "tmcompress: %s\n", e.what());
    return 2;
  }
  std::vector<Case> cases = build_cases(t);
  std::map<std::string, int> blocked;
  int pass = 0;
  uint64_t orig_total = 0, kept_total = 0;
  double worst_frac = 0;
  auto start = std::chrono::steady_clock::now();
  std::printf("compression suite, profile %s%s\n", t.profile.name.c_str(), self_check ? " (self-check)" : "");
  for (const Case& c : cases) {
    SignalGen g(c.sensor, t.profile.seed);
    std::vector<Point> pts;
    g.range(c.t0, c.t1, pts);
    CompressParams params{c.bound, c.sensor.interp, c.sensor.period_ns};
    std::string verdict;
    try {
      std::vector<Point> kept = self_check ? pts : compress_series(pts, params);
      CheckReport r = check_compression(pts, kept, params);
      if (r.ok) {
        ++pass;
        orig_total += r.original;
        kept_total += r.kept;
        double span = c.sensor.hi - c.sensor.lo;
        if (span > 0 && r.worst / span > worst_frac) worst_frac = r.worst / span;
        char buf[96];
        std::snprintf(buf, sizeof buf, "PASS ratio %.2f:1 worst %.3g", r.ratio(), r.worst);
        verdict = buf;
      } else {
        verdict = "FAIL " + std::to_string(r.violations) + " violation(s): " + r.first_error;
      }
    } catch (const NotImplemented& e) {
      ++blocked[e.task()];
      verdict = std::string("FAIL ") + e.what();
    }
    std::printf("  %s %-11s %-12s %8zu pts bound %-10.4g %s\n", c.id.c_str(), sensor_kind_name(c.sensor.kind),
                c.window, pts.size(), c.bound, verdict.c_str());
  }
  double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
  std::printf("compression: %d/%zu cases pass (%.1f s)\n", pass, cases.size(), secs);
  if (kept_total > 0)
    std::printf("aggregate ratio over passing cases: %.2f:1 (budget C01 wants >= 12:1 on the full live mix)\n",
                static_cast<double>(orig_total) / static_cast<double>(kept_total));
  if (pass > 0) std::printf("worst deviation in a passing case: %.4g%% of span\n", worst_frac * 100);
  for (auto& [task, n] : blocked) std::printf("  blocked by %s: %d case(s)\n", task.c_str(), n);
  return pass == static_cast<int>(cases.size()) ? 0 : 1;
}
