// tmbench: measures every budget in bench/budgets.json that can be measured
// today and reports the rest as blocked by the task named in the file.
//
//   tmbench --profile full [--budgets bench/budgets.json]
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

#include "common/args.h"
#include "common/json.h"
#include "common/notimpl.h"
#include "gen/profile.h"
#include "gen/signal.h"
#include "point/point.h"
#include "storage/store.h"

using namespace tidemark;

namespace {

using Clock = std::chrono::steady_clock;

double seconds_since(Clock::time_point a) { return std::chrono::duration<double>(Clock::now() - a).count(); }

// P01: encode and decode one-second batches from the profile's live mix.
double measure_codec(const Tree& t) {
  std::vector<SensorPoint> batch;
  std::vector<Point> buf;
  for (const Sensor& s : t.sensors) {
    SignalGen g(s, t.profile.seed);
    buf.clear();
    g.range(kLiveStartNs, kLiveStartNs + 1000000000LL, buf);
    for (const Point& p : buf) batch.push_back({s.id, p});
    if (batch.size() > 200000) break;
  }
  std::vector<uint8_t> bytes;
  std::vector<SensorPoint> back;
  size_t moved = 0;
  auto a = Clock::now();
  while (seconds_since(a) < 1.0) {
    encode_batch(batch, bytes);
    DecodeResult r = decode_batch(bytes.data(), bytes.size(), back);
    if (!r.ok) throw std::runtime_error("codec round trip failed: " + r.error);
    moved += bytes.size();
  }
  return static_cast<double>(moved) / 1e6 / seconds_since(a);
}

// Harness check: the generator must outrun the ingest budget, or I01 would
// measure the generator instead of the store.
double measure_generator(const Tree& t, int threads) {
  std::vector<uint64_t> counts(static_cast<size_t>(threads), 0);
  auto a = Clock::now();
  std::vector<std::thread> pool;
  for (int w = 0; w < threads; ++w) {
    pool.emplace_back([&, w] {
      std::vector<Point> buf;
      for (size_t i = static_cast<size_t>(w); i < t.sensors.size() && i < 20000; i += static_cast<size_t>(threads)) {
        SignalGen g(t.sensors[i], t.profile.seed);
        buf.clear();
        g.range(kLiveStartNs, kLiveStartNs + 10LL * 1000000000LL, buf);
        counts[static_cast<size_t>(w)] += buf.size();
      }
    });
  }
  for (auto& th : pool) th.join();
  uint64_t n = 0;
  for (uint64_t c : counts) n += c;
  return static_cast<double>(n) / seconds_since(a);
}

}  // namespace

int main(int argc, char** argv) {
  Args args(argc, argv);
  Tree t;
  json::Value budgets;
  try {
    t = build_tree(profile_by_name(args.get("profile", "dev")));
    budgets = json::parse_file(args.get("budgets", std::string(TM_SOURCE_DIR) + "/bench/budgets.json"));
  } catch (const std::exception& e) {
    std::fprintf(stderr, "tmbench: %s\n", e.what());
    return 2;
  }
  bool full = t.profile.name == "full";
  std::printf("budgets, profile %s%s\n", t.profile.name.c_str(), full ? "" : " (NOT ELIGIBLE except budgets marked any)");

  // The store-backed budgets all start by opening a store.
  std::string store_error;
  try {
    Store::open("data/bench-" + t.profile.name, StoreOptions{});
  } catch (const std::exception& e) {
    store_error = e.what();
  }

  int met = 0, total = 0;
  for (const json::Value& b : budgets.at("budgets").arr) {
    ++total;
    const std::string& id = b.string("id");
    const std::string& profile = b.string("profile");
    double target = b.number("target");
    bool want_min = b.string("direction") == "min";
    bool eligible = profile == "any" || full;
    std::string line;
    char buf[256];
    if (id == "P01") {
      double v = measure_codec(t);
      bool ok = want_min ? v >= target : v <= target;
      std::snprintf(buf, sizeof buf, "%.0f %s (target %s %.0f) %s", v, b.string("metric").c_str(),
                    want_min ? ">=" : "<=", target, ok ? (eligible ? "MET" : "met, NOT ELIGIBLE") : "MISSED");
      if (ok && eligible) ++met;
      line = buf;
    } else {
      line = "BLOCKED by " + b.string("blocked_by") + (store_error.empty() ? "" : " (" + store_error + ")");
      if (!eligible) line += ", NOT ELIGIBLE on this profile";
    }
    std::printf("  %s %-60.60s %s\n", id.c_str(), b.string("name").c_str(), line.c_str());
  }
  std::printf("budgets met: %d/%d\n", met, total);

  double g1 = measure_generator(t, 1), g4 = measure_generator(t, 4);
  double need = 3 * t.live_rate();
  std::printf("harness: generator %.0f readings/s on 1 thread, %.0f on 4 (needs >= %.0f, 3x the live rate) %s\n",
              g1, g4, need, g4 >= need ? "ok" : "TOO SLOW (TM-1305)");
  return 0;
}
