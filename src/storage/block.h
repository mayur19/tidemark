// Column blocks (SPEC §6.2): kept points of one sensor for one time slice,
// timestamps and values encoded separately.
#pragma once

#include <cstdint>
#include <vector>

#include "point/point.h"

namespace tidemark {

struct BlockHeader {
  uint32_t sensor = 0;
  int64_t t_first = 0, t_last = 0;
  uint32_t count = 0;
};

// Timestamps: delta-of-delta with variable-length integers (TM-401).
// Values: XOR against the previous value with leading/trailing zero runs (TM-402).
// Quality: run-length (TM-403).
void encode_block(uint32_t sensor, const std::vector<Point>& pts, std::vector<uint8_t>& out);
BlockHeader decode_block(const uint8_t* data, size_t n, std::vector<Point>& out);

}  // namespace tidemark
