// tmgen: inspect and emit the generated corpus.
//
//   tmgen --profile dev --stats
//   tmgen --profile dev --tree
//   tmgen --profile dev --digest
//   tmgen --profile dev --sensor 15 --from-day 0 --days 1      (CSV)
//   tmgen --profile full --emit-live 60 --out live.tmb         (batch file)
#include <cstdio>
#include <fstream>
#include <vector>

#include "common/args.h"
#include "gen/profile.h"
#include "gen/signal.h"
#include "point/point.h"

using namespace tidemark;

namespace {

constexpr int64_t kSec = 1000000000LL;

void stats(const Tree& t) {
  size_t archive = t.archive_sensors().size();
  double archive_points = static_cast<double>(archive) * static_cast<double>(kArchiveSpanNs / kArchivePeriodNs);
  std::printf("profile          %s\n", t.profile.name.c_str());
  std::printf("sites            %zu\n", t.sites.size());
  std::printf("units            %zu\n", t.units.size());
  std::printf("sensors          %zu\n", t.sensors.size());
  std::printf("archive sensors  %zu (ten years at one reading a minute)\n", archive);
  std::printf("live rate        %.0f readings/s (nominal, before gaps)\n", t.live_rate());
  std::printf("live window      %d s\n", t.profile.live_seconds);
  std::printf("archive readings %.3e (nominal, before gaps)\n", archive_points);
}

int emit_live(const Tree& t, int seconds, const std::string& path) {
  std::ofstream out(path, std::ios::binary);
  if (!out) {
    std::fprintf(stderr, "cannot write %s\n", path.c_str());
    return 1;
  }
  std::vector<SignalGen> gens;
  for (const Sensor& s : t.sensors) gens.emplace_back(s, t.profile.seed);
  std::vector<Point> buf;
  std::vector<SensorPoint> batch;
  std::vector<uint8_t> bytes;
  uint64_t total = 0;
  for (int sec = 0; sec < seconds; ++sec) {
    batch.clear();
    int64_t a = kLiveStartNs + sec * kSec, b = a + kSec;
    for (const SignalGen& g : gens) {
      buf.clear();
      g.range(a, b, buf);
      for (const Point& p : buf) batch.push_back({g.sensor().id, p});
    }
    encode_batch(batch, bytes);
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    total += batch.size();
  }
  std::printf("wrote %llu readings in %d one-second batches to %s\n", static_cast<unsigned long long>(total), seconds,
              path.c_str());
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  Args args(argc, argv);
  try {
    Tree t = build_tree(profile_by_name(args.get("profile", "dev")));
    if (args.has("tree")) {
      std::printf("%s\n", tree_json(t).c_str());
    } else if (args.has("digest")) {
      uint64_t n = 0;
      uint64_t d = corpus_digest(t, 60, 30, &n);
      std::printf("%016llx %llu\n", static_cast<unsigned long long>(d), static_cast<unsigned long long>(n));
    } else if (args.has("sensor")) {
      uint32_t id = static_cast<uint32_t>(args.num("sensor", 0));
      if (id >= t.sensors.size()) {
        std::fprintf(stderr, "no sensor %u\n", id);
        return 1;
      }
      const Sensor& s = t.sensors[id];
      SignalGen g(s, t.profile.seed);
      int64_t from = s.start_ns + args.num("from-day", 0) * 86400 * kSec;
      int64_t to = from + args.num("days", 1) * 86400 * kSec;
      std::vector<Point> pts;
      g.range(from, to, pts);
      std::printf("t_ns,value,quality\n");
      for (const Point& p : pts) std::printf("%lld,%.17g,%s\n", static_cast<long long>(p.t), p.v, quality_name(p.q));
    } else if (args.has("emit-live")) {
      return emit_live(t, static_cast<int>(args.num("emit-live", 1)), args.get("out", "live.tmb"));
    } else {
      stats(t);
    }
  } catch (const std::exception& e) {
    std::fprintf(stderr, "tmgen: %s\n", e.what());
    return 1;
  }
  return 0;
}
