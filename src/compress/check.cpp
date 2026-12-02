#include "compress/check.h"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace tidemark {
namespace {

bool is_gap(const Point& a, const Point& b, const CompressParams& p) { return b.t - a.t > 2 * p.period_ns; }

std::string at(const char* what, const Point& pt) {
  std::ostringstream o;
  o.precision(17);
  o << what << " at t=" << pt.t << " v=" << pt.v;
  return o.str();
}

}  // namespace

bool reconstruct(const std::vector<Point>& kept, const CompressParams& p, int64_t t, double* out) {
  auto it = std::lower_bound(kept.begin(), kept.end(), t, [](const Point& a, int64_t x) { return a.t < x; });
  if (it != kept.end() && it->t == t) {
    *out = it->v;
    return true;
  }
  if (it == kept.begin() || it == kept.end()) return false;
  const Point& a = *(it - 1);
  const Point& b = *it;
  if (a.q == Quality::Bad || b.q == Quality::Bad) return false;
  if (p.interp == Interp::Step) {
    *out = a.v;
  } else {
    double f = static_cast<double>(t - a.t) / static_cast<double>(b.t - a.t);
    *out = a.v + (b.v - a.v) * f;
  }
  return true;
}

CheckReport check_compression(const std::vector<Point>& original, const std::vector<Point>& kept,
                              const CompressParams& p) {
  CheckReport r;
  r.original = original.size();
  r.kept = kept.size();
  auto fail = [&](const std::string& why) {
    ++r.violations;
    if (r.ok) r.first_error = why;
    r.ok = false;
  };
  if (original.empty()) {
    if (!kept.empty()) fail("kept points from an empty series");
    return r;
  }
  if (kept.empty()) {
    fail("nothing kept");
    return r;
  }

  // Rule 1: kept points are original points, unchanged and in order.
  // Rule 2: the first and last points, every bad point, every point whose
  // quality differs from the one before it, and both points around every gap
  // are kept.
  std::vector<char> must(original.size(), 0);
  must.front() = must.back() = 1;
  for (size_t i = 0; i < original.size(); ++i) {
    if (original[i].q == Quality::Bad) must[i] = 1;
    if (i > 0 && original[i].q != original[i - 1].q) must[i] = must[i - 1] = 1;
    if (i > 0 && is_gap(original[i - 1], original[i], p)) must[i] = must[i - 1] = 1;
  }
  size_t j = 0;
  std::vector<char> is_kept(original.size(), 0);
  for (const Point& k : kept) {
    while (j < original.size() && original[j].t < k.t) ++j;
    if (j == original.size() || !(original[j] == k)) {
      fail(at("kept point is not an original reading", k));
      return r;
    }
    is_kept[j++] = 1;
  }
  for (size_t i = 0; i < original.size(); ++i)
    if (must[i] && !is_kept[i]) fail(at("required point dropped", original[i]));

  // Rule 3: heartbeat - no two kept neighbours more than kMaxHoldNs apart,
  // unless they are neighbours in the original too (a gap lies between them).
  std::vector<size_t> kept_index;
  for (size_t i = 0; i < original.size(); ++i)
    if (is_kept[i]) kept_index.push_back(i);
  for (size_t i = 1; i < kept_index.size(); ++i) {
    const Point& a = original[kept_index[i - 1]];
    const Point& b = original[kept_index[i]];
    if (b.t - a.t > kMaxHoldNs && kept_index[i] != kept_index[i - 1] + 1)
      fail(at("kept points further apart than the heartbeat", b));
  }

  // Rule 4: every dropped reading reads back within the bound.
  for (size_t i = 0; i < original.size(); ++i) {
    if (is_kept[i]) continue;
    double v;
    if (!reconstruct(kept, p, original[i].t, &v)) {
      fail(at("dropped reading cannot be read back", original[i]));
      continue;
    }
    double dev = std::fabs(v - original[i].v);
    r.worst = std::max(r.worst, dev);
    double slack = p.bound == 0 ? 0 : p.bound * 1e-12;
    if (dev > p.bound + slack) fail(at("deviation over the bound", original[i]));
  }
  return r;
}

}  // namespace tidemark
