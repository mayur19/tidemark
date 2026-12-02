#include <dirent.h>

#include <algorithm>
#include <fstream>
#include <map>
#include <sstream>
#include <string>

#include "check.h"
#include "query/compare.h"
#include "query/downsample.h"

using namespace tidemark;

namespace {

struct Fixture {
  int64_t t0 = 0, t1 = 0;
  int width = 0;
  std::vector<Point> pts;
  std::map<int, Bucket> buckets;
  bool rest_empty = false;
  bool prev_given = false, next_given = false;
  std::optional<Point> prev, next;
};

Quality quality_of(const std::string& s) {
  if (s == "B") return Quality::Bad;
  if (s == "U") return Quality::Uncertain;
  return Quality::Good;
}

Point read_point(std::istringstream& in) {
  Point p;
  in >> p.t >> p.v;
  return p;
}

Fixture load(const std::string& path) {
  Fixture f;
  std::ifstream in(path);
  std::string line;
  while (std::getline(in, line)) {
    if (line.empty() || line[0] == '#') continue;
    std::istringstream ls(line);
    std::string word;
    ls >> word;
    if (word == "range") {
      std::string w;
      ls >> f.t0 >> f.t1 >> w >> f.width;
    } else if (word == "p") {
      Point p = read_point(ls);
      std::string q;
      if (ls >> q) p.q = quality_of(q);
      f.pts.push_back(p);
    } else if (word == "bucket" || word == "empty") {
      int i;
      Bucket b;
      ls >> i >> b.t_begin >> b.t_end;
      std::string key;
      while (ls >> key) {
        if (key == "count") ls >> b.count;
        else if (key == "bad") ls >> b.bad;
        else if (key == "first") b.first = read_point(ls);
        else if (key == "last") b.last = read_point(ls);
        else if (key == "min") b.min = read_point(ls);
        else if (key == "max") b.max = read_point(ls);
      }
      f.buckets[i] = b;
    } else if (word == "empty-rest") {
      f.rest_empty = true;
    } else if (word == "prev" || word == "next") {
      std::string rest;
      std::getline(ls, rest);
      std::optional<Point> p;
      if (rest.find("none") == std::string::npos) {
        std::istringstream ps(rest);
        p = read_point(ps);
      }
      (word == "prev" ? f.prev : f.next) = p;
      (word == "prev" ? f.prev_given : f.next_given) = true;
    }
  }
  return f;
}

std::vector<std::string> fixture_files() {
  std::string dir = std::string(TM_SOURCE_DIR) + "/tests/fixtures/downsample";
  std::vector<std::string> out;
  if (DIR* d = opendir(dir.c_str())) {
    while (dirent* e = readdir(d)) {
      std::string n = e->d_name;
      if (n.size() > 4 && n.substr(n.size() - 4) == ".txt") out.push_back(dir + "/" + n);
    }
    closedir(d);
  }
  std::sort(out.begin(), out.end());
  return out;
}

bool same_point(const Point& a, const Point& b) { return a.t == b.t && a.v == b.v; }

}  // namespace

TEST(downsample_hand_worked_fixtures) {
  std::vector<std::string> files = fixture_files();
  CHECK_EQ(files.size(), size_t{6});
  for (const std::string& path : files) {
    Fixture f = load(path);
    TrendResult r = reference_downsample(f.pts, f.t0, f.t1, f.width);
    CHECK_EQ(r.buckets.size(), static_cast<size_t>(f.width));
    CHECK(f.prev_given && f.next_given);
    for (int i = 0; i < f.width; ++i) {
      const Bucket& got = r.buckets[i];
      auto it = f.buckets.find(i);
      if (it == f.buckets.end()) {
        CHECK(f.rest_empty);
        if (!(got.count == 0 && got.bad == 0)) record_failure(path.c_str(), i, "expected empty bucket");
        continue;
      }
      const Bucket& want = it->second;
      bool ok = got.t_begin == want.t_begin && got.t_end == want.t_end && got.count == want.count && got.bad == want.bad;
      if (ok && want.count > 0)
        ok = same_point(got.first, want.first) && same_point(got.last, want.last) && same_point(got.min, want.min) &&
             same_point(got.max, want.max);
      if (!ok) record_failure(path.c_str(), i, "bucket differs from the hand-worked answer");
    }
    CHECK_EQ(r.prev.has_value(), f.prev.has_value());
    if (r.prev && f.prev) CHECK(same_point(*r.prev, *f.prev));
    CHECK_EQ(r.next.has_value(), f.next.has_value());
    if (r.next && f.next) CHECK(same_point(*r.next, *f.next));
  }
}

TEST(downsample_rejects_bad_windows) {
  bool threw = false;
  try {
    reference_downsample({}, 10, 10, 4);
  } catch (const std::invalid_argument&) {
    threw = true;
  }
  CHECK(threw);
  threw = false;
  try {
    reference_downsample({}, 0, 3, 4);
  } catch (const std::invalid_argument&) {
    threw = true;
  }
  CHECK(threw);
}

TEST(compare_exact_and_bounded) {
  std::vector<Point> pts = {{1, 1.0}, {2, 5.0}, {3, 2.0}, {11, 4.0}};
  TrendResult ref = reference_downsample(pts, 0, 20, 2);
  CHECK(!compare_trend(ref, ref, 0).has_value());

  TrendResult close = ref;
  close.buckets[0].max.v = 5.05;
  CHECK(compare_trend(ref, close, 0).has_value());   // exact sensors must match bit for bit
  CHECK(!compare_trend(ref, close, 0.1).has_value()); // lossy sensors may differ within the bound
  CHECK(compare_trend(ref, close, 0.01).has_value());

  TrendResult wrong_count = ref;
  wrong_count.buckets[1].count = 2;
  CHECK(compare_trend(ref, wrong_count, 1.0).has_value());  // counts are always exact

  TrendResult outside = ref;
  outside.buckets[0].min.t = 15;
  CHECK(compare_trend(ref, outside, 1.0).has_value());  // timestamps must sit in their bucket
}
