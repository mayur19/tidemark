// Generated equipment trees (SPEC §3). A profile fixes the shape of the tree
// and the seed; everything else is derived from hashes, so a tree is the same
// on every machine.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace tidemark {

// End of the ten-year archive and start of live data: 2026-01-01T00:00:00Z.
constexpr int64_t kLiveStartNs = 1767225600LL * 1000000000LL;
// The archive covers 3,653 days (2016-01-01 to 2026-01-01).
constexpr int64_t kArchiveSpanNs = 3653LL * 86400LL * 1000000000LL;
constexpr int64_t kArchiveStartNs = kLiveStartNs - kArchiveSpanNs;
constexpr int64_t kArchivePeriodNs = 60LL * 1000000000LL;

enum class SiteKind { Plant, Pipeline, PowerStation };
enum class SensorKind { Temperature, Pressure, Flow, Level, Vibration, Valve, Counter, Status };
enum class Interp { Linear, Step };

const char* site_kind_name(SiteKind k);
const char* sensor_kind_name(SensorKind k);
const char* interp_name(Interp i);

struct Profile {
  std::string name;
  uint64_t seed = 0;
  int sites = 0;
  int units_per_site = 0;
  int sensors_per_unit = 0;
  int archive_every = 0;  // every Nth sensor also has ten years of history
  int live_seconds = 0;   // live data loaded for the trend suite and the ingest test
};

// "dev" (120 sensors), "ci" (2,000) and "full" (200,000). Throws on unknown names.
Profile profile_by_name(const std::string& name);

struct Site {
  int id = 0;
  SiteKind kind = SiteKind::Plant;
  std::string name;
};

struct Unit {
  int id = 0;
  int site = 0;
  std::string name;
};

struct Sensor {
  uint32_t id = 0;
  int unit = 0;
  std::string tag;
  SensorKind kind = SensorKind::Temperature;
  std::string uom;
  double lo = 0, hi = 0;   // engineering range
  double noise = 0;        // standard deviation of the noise, engineering units
  double resolution = 0;   // values are rounded to a multiple of this
  double bound = 0;        // compression deviation allowed (0 = lossless)
  Interp interp = Interp::Linear;
  int64_t period_ns = 0;   // nominal sample period
  int64_t start_ns = 0;    // first sample time (archive sensors start in 2016)
  bool archive = false;
};

struct Tree {
  Profile profile;
  std::vector<Site> sites;
  std::vector<Unit> units;
  std::vector<Sensor> sensors;

  // Sum of 1/period over all sensors, in readings per second.
  double live_rate() const;
  std::vector<uint32_t> archive_sensors() const;
};

Tree build_tree(const Profile& p);

// The tree as JSON: {"profile":..., "sites":[{"name", "kind", "units":[{"name", "sensors":[...]}]}]}
std::string tree_json(const Tree& t);

}  // namespace tidemark
