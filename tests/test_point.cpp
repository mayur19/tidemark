#include <cmath>
#include <limits>

#include "check.h"
#include "point/point.h"

using namespace tidemark;

namespace {

std::vector<SensorPoint> sample_batch() {
  return {{0, {1767225600000000000LL, 12.5, Quality::Good}},
          {7, {1767225600050000000LL, -0.0, Quality::Uncertain}},
          {4294967295u, {-5, 0, Quality::Bad}},
          {3, {9223372036854775807LL, 1e308, Quality::Good}}};
}

}  // namespace

TEST(batch_round_trip) {
  std::vector<uint8_t> bytes;
  encode_batch(sample_batch(), bytes);
  CHECK_EQ(bytes.size(), kBatchHeaderSize + 4 * kBatchRecordSize);
  std::vector<SensorPoint> back;
  DecodeResult r = decode_batch(bytes.data(), bytes.size(), back);
  CHECK(r.ok);
  CHECK_EQ(back.size(), size_t{4});
  auto want = sample_batch();
  for (size_t i = 0; i < back.size() && i < want.size(); ++i) {
    CHECK_EQ(back[i].sensor, want[i].sensor);
    CHECK(back[i].p == want[i].p);
  }
  CHECK(std::signbit(back[1].p.v));  // negative zero survives
}

TEST(batch_empty_round_trip) {
  std::vector<uint8_t> bytes;
  encode_batch({}, bytes);
  std::vector<SensorPoint> back;
  CHECK(decode_batch(bytes.data(), bytes.size(), back).ok);
  CHECK(back.empty());
}

TEST(batch_detects_every_single_bit_flip) {
  std::vector<uint8_t> bytes;
  encode_batch(sample_batch(), bytes);
  std::vector<SensorPoint> back;
  int missed = 0;
  for (size_t i = 0; i < bytes.size(); ++i)
    for (int bit = 0; bit < 8; ++bit) {
      std::vector<uint8_t> bad = bytes;
      bad[i] ^= static_cast<uint8_t>(1 << bit);
      if (decode_batch(bad.data(), bad.size(), back).ok) ++missed;
    }
  CHECK_EQ(missed, 0);
}

TEST(batch_detects_truncation_and_extension) {
  std::vector<uint8_t> bytes;
  encode_batch(sample_batch(), bytes);
  std::vector<SensorPoint> back;
  for (size_t n = 0; n < bytes.size(); ++n) CHECK(!decode_batch(bytes.data(), n, back).ok);
  bytes.push_back(0);
  CHECK(!decode_batch(bytes.data(), bytes.size(), back).ok);
}

TEST(batch_rejects_non_finite_and_unknown_quality) {
  std::vector<uint8_t> bytes;
  std::vector<SensorPoint> back;
  encode_batch({{1, {0, std::numeric_limits<double>::quiet_NaN(), Quality::Good}}}, bytes);
  DecodeResult r = decode_batch(bytes.data(), bytes.size(), back);
  CHECK(!r.ok);
  CHECK(r.error.find("non-finite") != std::string::npos);
  CHECK(back.empty());
  encode_batch({{1, {0, std::numeric_limits<double>::infinity(), Quality::Good}}}, bytes);
  CHECK(!decode_batch(bytes.data(), bytes.size(), back).ok);
  CHECK(quality_valid(0x00) && quality_valid(0x40) && quality_valid(0xC0));
  CHECK(!quality_valid(0x80) && !quality_valid(0x01));
}
