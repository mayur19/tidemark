#include "point/point.h"

#include <cmath>
#include <cstring>

#include "common/crc32c.h"

namespace tidemark {
namespace {

void put32(uint8_t* p, uint32_t v) {
  for (int i = 0; i < 4; ++i) p[i] = static_cast<uint8_t>(v >> (8 * i));
}
void put64(uint8_t* p, uint64_t v) {
  for (int i = 0; i < 8; ++i) p[i] = static_cast<uint8_t>(v >> (8 * i));
}
uint32_t get32(const uint8_t* p) {
  uint32_t v = 0;
  for (int i = 3; i >= 0; --i) v = (v << 8) | p[i];
  return v;
}
uint64_t get64(const uint8_t* p) {
  uint64_t v = 0;
  for (int i = 7; i >= 0; --i) v = (v << 8) | p[i];
  return v;
}

}  // namespace

const char* quality_name(Quality q) {
  switch (q) {
    case Quality::Good: return "good";
    case Quality::Uncertain: return "uncertain";
    case Quality::Bad: return "bad";
  }
  return "?";
}

bool quality_valid(uint8_t raw) { return raw == 0x00 || raw == 0x40 || raw == 0xC0; }

bool Point::operator==(const Point& o) const {
  uint64_t a, b;
  std::memcpy(&a, &v, 8);
  std::memcpy(&b, &o.v, 8);
  return t == o.t && a == b && q == o.q;
}

void encode_batch(const std::vector<SensorPoint>& pts, std::vector<uint8_t>& out) {
  out.resize(kBatchHeaderSize + kBatchRecordSize * pts.size());
  uint8_t* rec = out.data() + kBatchHeaderSize;
  for (const SensorPoint& sp : pts) {
    uint64_t bits;
    std::memcpy(&bits, &sp.p.v, 8);
    put32(rec, sp.sensor);
    put64(rec + 4, static_cast<uint64_t>(sp.p.t));
    put64(rec + 12, bits);
    rec[20] = static_cast<uint8_t>(sp.p.q);
    rec += kBatchRecordSize;
  }
  uint8_t* h = out.data();
  std::memcpy(h, "TMB1", 4);
  put32(h + 4, static_cast<uint32_t>(pts.size()));
  put32(h + 8, crc32c(out.data() + kBatchHeaderSize, out.size() - kBatchHeaderSize));
  put32(h + 12, crc32c(h, 12));
}

DecodeResult decode_batch(const uint8_t* data, size_t n, std::vector<SensorPoint>& out) {
  out.clear();
  if (n < kBatchHeaderSize) return {false, "short header"};
  if (std::memcmp(data, "TMB1", 4) != 0) return {false, "bad magic"};
  if (crc32c(data, 12) != get32(data + 12)) return {false, "header checksum mismatch"};
  uint32_t count = get32(data + 4);
  if (count > kBatchMaxCount) return {false, "count exceeds limit"};
  if (n != kBatchHeaderSize + static_cast<size_t>(count) * kBatchRecordSize)
    return {false, "length does not match count"};
  if (crc32c(data + kBatchHeaderSize, n - kBatchHeaderSize) != get32(data + 8))
    return {false, "payload checksum mismatch"};
  out.resize(count);
  const uint8_t* rec = data + kBatchHeaderSize;
  for (uint32_t i = 0; i < count; ++i, rec += kBatchRecordSize) {
    SensorPoint& sp = out[i];
    sp.sensor = get32(rec);
    sp.p.t = static_cast<int64_t>(get64(rec + 4));
    uint64_t bits = get64(rec + 12);
    std::memcpy(&sp.p.v, &bits, 8);
    if (!quality_valid(rec[20])) {
      out.clear();
      return {false, "unknown quality code in record " + std::to_string(i)};
    }
    sp.p.q = static_cast<Quality>(rec[20]);
    if (!std::isfinite(sp.p.v)) {
      out.clear();
      return {false, "non-finite value in record " + std::to_string(i)};
    }
  }
  return {true, ""};
}

}  // namespace tidemark
