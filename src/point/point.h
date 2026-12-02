// Readings and the ingest batch format (SPEC §2).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace tidemark {

enum class Quality : uint8_t { Bad = 0x00, Uncertain = 0x40, Good = 0xC0 };

const char* quality_name(Quality q);
bool quality_valid(uint8_t raw);

// One reading of one sensor. Timestamps are nanoseconds since the Unix epoch.
struct Point {
  int64_t t = 0;
  double v = 0;
  Quality q = Quality::Good;

  bool operator==(const Point& o) const;
};

struct SensorPoint {
  uint32_t sensor = 0;
  Point p;
};

// Batch wire format v1:
//   header (16 bytes): "TMB1" | u32 count | u32 payload crc32c | u32 header crc32c
//   payload: count records of 21 bytes: u32 sensor | i64 t | f64 v | u8 quality
// All integers little-endian; values are IEEE-754 binary64 bit patterns.
constexpr size_t kBatchHeaderSize = 16;
constexpr size_t kBatchRecordSize = 21;
constexpr uint32_t kBatchMaxCount = 1u << 24;

void encode_batch(const std::vector<SensorPoint>& pts, std::vector<uint8_t>& out);

struct DecodeResult {
  bool ok = false;
  std::string error;  // empty when ok
};

// Decodes into `out` (cleared first). Rejects anything that is not exactly a
// valid batch: wrong magic, bad checksum, wrong length, unknown quality code,
// or a non-finite value.
DecodeResult decode_batch(const uint8_t* data, size_t n, std::vector<SensorPoint>& out);

}  // namespace tidemark
