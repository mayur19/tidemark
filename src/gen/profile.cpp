#include "gen/profile.h"

#include <cstdio>
#include <stdexcept>

#include "common/hash.h"
#include "common/json.h"

namespace tidemark {
namespace {

constexpr uint64_t kSaltKind = 0x6b696e64;
constexpr uint64_t kSaltPeriod = 0x70657264;

struct KindSpec {
  SensorKind kind;
  const char* tag;
  const char* uom;
  double lo, hi;
  double noise_frac, res_frac, bound_frac;
  Interp interp;
};

// Noise, resolution and compression bound are fractions of the span.
const KindSpec kKinds[] = {
    {SensorKind::Temperature, "TT", "degC", 0, 400, 0.002, 1e-4, 0.001, Interp::Linear},
    {SensorKind::Pressure, "PT", "kPa", 0, 2500, 0.001, 1e-4, 0.0025, Interp::Linear},
    {SensorKind::Flow, "FT", "m3/h", 0, 1200, 0.004, 1e-4, 0.005, Interp::Linear},
    {SensorKind::Level, "LT", "%", 0, 100, 0.0015, 1e-3, 0.002, Interp::Linear},
    {SensorKind::Vibration, "VT", "mm/s", 0, 50, 0.03, 1e-3, 0.01, Interp::Linear},
    {SensorKind::Valve, "ZT", "%", 0, 100, 0.0, 0.005, 0.0, Interp::Step},
    {SensorKind::Counter, "FQ", "m3", 0, 1e7, 0.0, 0.0, 0.0, Interp::Linear},
    {SensorKind::Status, "XS", "", 0, 1, 0.0, 0.0, 0.0, Interp::Step},
};

const KindSpec& pick_kind(double u) {
  // temp 22%, pressure 20%, flow 18%, level 12%, vibration 8%, valve 10%,
  // counter 4%, status 6%
  const double cut[] = {0.22, 0.42, 0.60, 0.72, 0.80, 0.90, 0.94, 1.01};
  for (int i = 0; i < 8; ++i)
    if (u < cut[i]) return kKinds[i];
  return kKinds[7];
}

int64_t pick_period(double u, SensorKind kind) {
  if (kind == SensorKind::Counter || kind == SensorKind::Status) return 1000000000LL;
  if (u < 0.40) return 50000000LL;     // 20 Hz
  if (u < 0.70) return 100000000LL;    // 10 Hz
  if (u < 0.90) return 1000000000LL;   // 1 Hz
  return 10000000000LL;                // every 10 s
}

std::string fmt(const char* f, int a, int b = 0) {
  char buf[64];
  std::snprintf(buf, sizeof buf, f, a, b);
  return buf;
}

}  // namespace

const char* site_kind_name(SiteKind k) {
  switch (k) {
    case SiteKind::Plant: return "plant";
    case SiteKind::Pipeline: return "pipeline";
    case SiteKind::PowerStation: return "power-station";
  }
  return "?";
}

const char* sensor_kind_name(SensorKind k) {
  switch (k) {
    case SensorKind::Temperature: return "temperature";
    case SensorKind::Pressure: return "pressure";
    case SensorKind::Flow: return "flow";
    case SensorKind::Level: return "level";
    case SensorKind::Vibration: return "vibration";
    case SensorKind::Valve: return "valve";
    case SensorKind::Counter: return "counter";
    case SensorKind::Status: return "status";
  }
  return "?";
}

const char* interp_name(Interp i) { return i == Interp::Linear ? "linear" : "step"; }

Profile profile_by_name(const std::string& name) {
  if (name == "dev") return {"dev", 0x7469646564657631ULL, 3, 4, 10, 15, 3600};
  if (name == "ci") return {"ci", 0x7469646563693031ULL, 8, 10, 25, 25, 1800};
  if (name == "full") return {"full", 0x746964656675756cULL, 40, 50, 100, 100, 600};
  throw std::invalid_argument("unknown profile: " + name + " (use dev, ci or full)");
}

double Tree::live_rate() const {
  double r = 0;
  for (const Sensor& s : sensors) r += 1e9 / static_cast<double>(s.period_ns);
  return r;
}

std::vector<uint32_t> Tree::archive_sensors() const {
  std::vector<uint32_t> out;
  for (const Sensor& s : sensors)
    if (s.archive) out.push_back(s.id);
  return out;
}

Tree build_tree(const Profile& p) {
  Tree t;
  t.profile = p;
  uint32_t next_sensor = 0;
  for (int si = 0; si < p.sites; ++si) {
    Site site;
    site.id = si;
    site.kind = static_cast<SiteKind>(si % 3);
    const char* prefix = site.kind == SiteKind::Plant ? "PLANT-%02d"
                         : site.kind == SiteKind::Pipeline ? "PIPELINE-%02d"
                                                           : "POWER-%02d";
    site.name = fmt(prefix, si + 1);
    t.sites.push_back(site);
    for (int ui = 0; ui < p.units_per_site; ++ui) {
      Unit unit;
      unit.id = static_cast<int>(t.units.size());
      unit.site = si;
      const char* uprefix = site.kind == SiteKind::Plant ? "UNIT-%02d"
                            : site.kind == SiteKind::Pipeline ? "STATION-%02d"
                                                              : "BLOCK-%02d";
      unit.name = fmt(uprefix, ui + 1);
      t.units.push_back(unit);
      for (int k = 0; k < p.sensors_per_unit; ++k) {
        Sensor s;
        s.id = next_sensor++;
        s.unit = unit.id;
        const KindSpec& ks = pick_kind(unit01(hash4(p.seed, s.id, kSaltKind, 0)));
        double span = ks.hi - ks.lo;
        s.kind = ks.kind;
        s.uom = ks.uom;
        s.lo = ks.lo;
        s.hi = ks.hi;
        s.noise = ks.noise_frac * span;
        s.resolution = ks.res_frac * span;
        s.bound = ks.bound_frac * span;
        s.interp = ks.interp;
        char tag[32];
        std::snprintf(tag, sizeof tag, "%s-%02d%02d", ks.tag, ui + 1, k + 1);
        s.tag = tag;
        s.archive = p.archive_every > 0 && s.id % static_cast<uint32_t>(p.archive_every) == 0;
        if (s.archive) {
          s.period_ns = kArchivePeriodNs;
          s.start_ns = kArchiveStartNs;
        } else {
          s.period_ns = pick_period(unit01(hash4(p.seed, s.id, kSaltPeriod, 0)), s.kind);
          s.start_ns = kLiveStartNs;
        }
        t.sensors.push_back(s);
      }
    }
  }
  return t;
}

std::string tree_json(const Tree& t) {
  std::string o = "{\"profile\":\"" + json::escape(t.profile.name) + "\",\"sites\":[";
  char num[160];
  for (size_t si = 0; si < t.sites.size(); ++si) {
    const Site& site = t.sites[si];
    if (si) o += ",";
    o += "{\"name\":\"" + json::escape(site.name) + "\",\"kind\":\"" + site_kind_name(site.kind) + "\",\"units\":[";
    bool first_unit = true;
    for (const Unit& u : t.units) {
      if (u.site != site.id) continue;
      if (!first_unit) o += ",";
      first_unit = false;
      o += "{\"name\":\"" + json::escape(u.name) + "\",\"sensors\":[";
      bool first_sensor = true;
      for (const Sensor& s : t.sensors) {
        if (s.unit != u.id) continue;
        if (!first_sensor) o += ",";
        first_sensor = false;
        std::snprintf(num, sizeof num,
                      "\"id\":%u,\"lo\":%.17g,\"hi\":%.17g,\"bound\":%.17g,\"periodNs\":%lld,\"startNs\":%lld",
                      s.id, s.lo, s.hi, s.bound, static_cast<long long>(s.period_ns),
                      static_cast<long long>(s.start_ns));
        o += std::string("{") + num + ",\"tag\":\"" + json::escape(s.tag) + "\",\"kind\":\"" +
             sensor_kind_name(s.kind) + "\",\"uom\":\"" + json::escape(s.uom) + "\",\"interp\":\"" +
             interp_name(s.interp) + "\",\"archive\":" + (s.archive ? "true" : "false") + "}";
      }
      o += "]}";
    }
    o += "]}";
  }
  return o + "]}";
}

}  // namespace tidemark
