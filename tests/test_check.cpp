#include "check.h"
#include "compress/check.h"

using namespace tidemark;

namespace {

constexpr int64_t P = 1000;  // nominal period for these hand-made series

std::vector<Point> ramp() {
  // Exactly linear from 0 to 10, then flat.
  std::vector<Point> v;
  for (int i = 0; i <= 10; ++i) v.push_back({i * P, static_cast<double>(i)});
  for (int i = 11; i <= 15; ++i) v.push_back({i * P, 10.0});
  return v;
}

std::vector<Point> pick(const std::vector<Point>& src, std::initializer_list<int> idx) {
  std::vector<Point> out;
  for (int i : idx) out.push_back(src[static_cast<size_t>(i)]);
  return out;
}

}  // namespace

TEST(checker_accepts_keeping_everything) {
  auto s = ramp();
  CheckReport r = check_compression(s, s, {0, Interp::Linear, P});
  CHECK(r.ok);
  CHECK_EQ(r.ratio(), 1.0);
}

TEST(checker_accepts_exact_linear_reduction) {
  auto s = ramp();
  CheckReport r = check_compression(s, pick(s, {0, 10, 15}), {0, Interp::Linear, P});
  CHECK(r.ok);
  CHECK_EQ(r.kept, uint64_t{3});
  CHECK(r.ratio() > 5.0);
}

TEST(checker_rejects_deviation_over_bound) {
  auto s = ramp();
  // Dropping the corner at index 10 leaves the line 3.33 units low there.
  CheckReport r = check_compression(s, pick(s, {0, 15}), {1.0, Interp::Linear, P});
  CHECK(!r.ok);
  CHECK(r.first_error.find("deviation over the bound") != std::string::npos);
  CHECK(check_compression(s, pick(s, {0, 15}), {3.4, Interp::Linear, P}).ok);
}

TEST(checker_step_interpolation_holds_previous_value) {
  std::vector<Point> s = {{0, 1}, {P, 1}, {2 * P, 1}, {3 * P, 4}, {4 * P, 4}};
  CHECK(check_compression(s, pick(s, {0, 3, 4}), {0, Interp::Step, P}).ok);
  // Read back as linear, the same kept points would invent values between 1 and 4.
  CHECK(!check_compression(s, pick(s, {0, 3, 4}), {0, Interp::Linear, P}).ok);
}

TEST(checker_requires_gap_borders_quality_changes_and_bad_points) {
  std::vector<Point> s = {{0, 1}, {P, 1}, {2 * P, 1}, {10 * P, 1}, {11 * P, 1}, {12 * P, 1}};
  CHECK(check_compression(s, pick(s, {0, 2, 3, 5}), {0.5, Interp::Linear, P}).ok);
  CheckReport gap = check_compression(s, pick(s, {0, 3, 5}), {0.5, Interp::Linear, P});
  CHECK(!gap.ok);
  CHECK(gap.first_error.find("required point dropped") != std::string::npos);

  std::vector<Point> q = {{0, 1}, {P, 1}, {2 * P, 1, Quality::Uncertain}, {3 * P, 1, Quality::Uncertain}, {4 * P, 1}};
  CHECK(check_compression(q, pick(q, {0, 1, 2, 3, 4}), {0.5, Interp::Linear, P}).ok);
  CHECK(!check_compression(q, pick(q, {0, 2, 3, 4}), {0.5, Interp::Linear, P}).ok);

  std::vector<Point> b = {{0, 1}, {P, 0, Quality::Bad}, {2 * P, 0, Quality::Bad}, {3 * P, 1}};
  CHECK(check_compression(b, b, {0.5, Interp::Linear, P}).ok);
  CHECK(!check_compression(b, pick(b, {0, 1, 3}), {0.5, Interp::Linear, P}).ok);
}

TEST(checker_rejects_altered_or_invented_points) {
  auto s = ramp();
  auto kept = pick(s, {0, 10, 15});
  kept[1].v += 1e-9;
  CHECK(!check_compression(s, kept, {1.0, Interp::Linear, P}).ok);
  auto invented = pick(s, {0, 15});
  invented.insert(invented.begin() + 1, Point{10 * P + 1, 10.0});
  CHECK(!check_compression(s, invented, {1.0, Interp::Linear, P}).ok);
}

TEST(checker_enforces_heartbeat) {
  constexpr int64_t kMin = 60LL * 1000000000LL;
  std::vector<Point> s;
  for (int i = 0; i <= 120; ++i) s.push_back({i * kMin, 5.0});  // two flat hours
  CHECK(!check_compression(s, pick(s, {0, 120}), {0.1, Interp::Linear, kMin}).ok);
  CHECK(check_compression(s, pick(s, {0, 60, 120}), {0.1, Interp::Linear, kMin}).ok);
}
