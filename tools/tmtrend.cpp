// tmtrend: the trend-query suite (SPEC §5.4).
//
// Loads the profile into a store (ten years of archive plus the live window),
// then runs 120 seeded queries and compares each answer with the reference
// computed from raw generated readings.
//
//   tmtrend --profile dev --store data/dev
//   tmtrend --profile dev --reference-only     time the reference alone
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "common/args.h"
#include "common/hash.h"
#include "common/notimpl.h"
#include "gen/profile.h"
#include "gen/signal.h"
#include "query/compare.h"
#include "query/downsample.h"
#include "storage/store.h"

using namespace tidemark;

namespace {

constexpr int64_t kSec = 1000000000LL;
constexpr int64_t kHour = 3600 * kSec;

struct Query {
  std::string id;
  TrendQuery q;
  const char* kind;
};

std::vector<Query> build_queries(const Tree& t) {
  std::vector<uint32_t> archive = t.archive_sensors();
  std::vector<uint32_t> live;
  for (const Sensor& s : t.sensors)
    if (!s.archive) live.push_back(s.id);
  const int widths[] = {400, 800, 1600, 3200};
  const int64_t live_end = kLiveStartNs + t.profile.live_seconds * kSec;
  std::vector<Query> out;
  uint64_t seed = t.profile.seed ^ 0x7472656e64ULL;
  for (int i = 0; i < 120; ++i) {
    uint64_t h = hash4(seed, static_cast<uint64_t>(i), 1, 0);
    uint64_t h2 = hash4(seed, static_cast<uint64_t>(i), 2, 0);
    Query q;
    char id[8];
    std::snprintf(id, sizeof id, "Q%03d", i + 1);
    q.id = id;
    q.q.width = widths[h % 4];
    if (i < 40) {
      q.kind = "ten-year";
      q.q.sensor = archive[h2 % archive.size()];
      q.q.t0 = kArchiveStartNs;
      q.q.t1 = kLiveStartNs;
    } else if (i < 80) {
      // Roughly log-uniform length: 2^k hours (k in 0..14) stretched by up
      // to 2x, so from one hour to about three and a half years.
      q.kind = "archive window";
      q.q.sensor = archive[h2 % archive.size()];
      int64_t k = static_cast<int64_t>(h % 15);
      int64_t stretch = 1024 + static_cast<int64_t>(hash4(seed, static_cast<uint64_t>(i), 3, 0) % 1024);
      int64_t len = (kHour << k) / 1024 * stretch;
      int64_t room = kArchiveSpanNs - len;
      q.q.t0 = kArchiveStartNs + static_cast<int64_t>(hash4(seed, static_cast<uint64_t>(i), 4, 0) % static_cast<uint64_t>(room));
      q.q.t1 = q.q.t0 + len;
    } else {
      q.kind = "live window";
      q.q.sensor = live[h2 % live.size()];
      int64_t span = live_end - kLiveStartNs;
      int64_t len = kSec * static_cast<int64_t>(1 + h % static_cast<uint64_t>(t.profile.live_seconds));
      int64_t room = span - len;
      q.q.t0 = kLiveStartNs + (room > 0 ? static_cast<int64_t>(hash4(seed, static_cast<uint64_t>(i), 4, 0) % static_cast<uint64_t>(room)) : 0);
      q.q.t1 = q.q.t0 + len;
    }
    out.push_back(q);
  }
  return out;
}

// The reference sees exactly what was loaded: from the sensor's first sample
// to the end of the live window, so edge points never come from data the
// store was not given.
TrendResult reference(const Tree& t, const TrendQuery& q) {
  const Sensor& s = t.sensors[q.sensor];
  SignalGen g(s, t.profile.seed);
  int64_t loaded_end = kLiveStartNs + t.profile.live_seconds * kSec;
  std::vector<Point> pts;
  g.range(std::max(q.t0 - kEdgeHorizonNs, s.start_ns), std::min(q.t1 + kEdgeHorizonNs, loaded_end), pts);
  return reference_downsample(pts, q.t0, q.t1, q.width);
}

// Loads ten years of archive and the live window into the store, in
// one-hour batches per sensor.
void load(Store& store, const Tree& t) {
  store.put_tree(t);
  std::vector<Point> buf;
  std::vector<SensorPoint> batch;
  for (const Sensor& s : t.sensors) {
    SignalGen g(s, t.profile.seed);
    int64_t end = kLiveStartNs + t.profile.live_seconds * kSec;
    for (int64_t a = s.start_ns; a < end; a += kHour) {
      buf.clear();
      batch.clear();
      g.range(a, std::min(a + kHour, end), buf);
      for (const Point& p : buf) batch.push_back({s.id, p});
      store.append(batch);
    }
  }
  store.flush();
}

}  // namespace

int main(int argc, char** argv) {
  Args args(argc, argv);
  Tree t;
  try {
    t = build_tree(profile_by_name(args.get("profile", "dev")));
  } catch (const std::exception& e) {
    std::fprintf(stderr, "tmtrend: %s\n", e.what());
    return 2;
  }
  std::vector<Query> queries = build_queries(t);

  if (args.has("reference-only")) {
    std::vector<double> ten_year_ms;
    for (const Query& q : queries) {
      auto a = std::chrono::steady_clock::now();
      TrendResult r = reference(t, q.q);
      double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count();
      if (std::string(q.kind) == "ten-year") ten_year_ms.push_back(ms);
      uint64_t n = 0;
      for (const Bucket& b : r.buckets) n += b.count + b.bad;
      std::printf("  %s %-14s sensor %-6u width %-4d %10llu readings %9.1f ms\n", q.id.c_str(), q.kind, q.q.sensor,
                  q.q.width, static_cast<unsigned long long>(n), ms);
    }
    std::sort(ten_year_ms.begin(), ten_year_ms.end());
    if (!ten_year_ms.empty())
      std::printf("reference ten-year median %.1f ms (budget Q01 for the engine: 25 ms)\n",
                  ten_year_ms[ten_year_ms.size() / 2]);
    return 0;
  }

  std::map<std::string, int> blocked;
  int pass = 0;
  std::unique_ptr<Store> store;
  std::string setup_error, setup_task;
  try {
    store = Store::open(args.get("store", "data/" + t.profile.name), StoreOptions{});
    load(*store, t);
  } catch (const NotImplemented& e) {
    setup_error = e.what();
    setup_task = e.task();
  } catch (const std::exception& e) {
    setup_error = e.what();
  }

  std::printf("trend suite, profile %s, %zu queries\n", t.profile.name.c_str(), queries.size());
  for (const Query& q : queries) {
    std::string verdict;
    if (!setup_error.empty()) {
      verdict = "FAIL store setup: " + setup_error;
      if (!setup_task.empty()) ++blocked[setup_task];
    } else {
      try {
        TrendResult got = store->trend(q.q);
        TrendResult want = reference(t, q.q);
        auto diff = compare_trend(want, got, t.sensors[q.q.sensor].bound);
        if (!diff) {
          ++pass;
          verdict = "PASS";
        } else {
          verdict = "FAIL " + *diff;
        }
      } catch (const NotImplemented& e) {
        ++blocked[e.task()];
        verdict = std::string("FAIL ") + e.what();
      }
    }
    if (q.id == "Q001" || verdict.rfind("PASS", 0) == 0 || setup_error.empty())
      std::printf("  %s %-14s sensor %-6u width %-4d %s\n", q.id.c_str(), q.kind, q.q.sensor, q.q.width, verdict.c_str());
  }
  if (!setup_error.empty()) std::printf("  (remaining queries fail the same way)\n");
  std::printf("trend: %d/%zu queries pass\n", pass, queries.size());
  for (auto& [task, n] : blocked) std::printf("  blocked by %s: %d query(ies)\n", task.c_str(), n);
  return pass == static_cast<int>(queries.size()) ? 0 : 1;
}
