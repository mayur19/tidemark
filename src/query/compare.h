// Comparing an engine trend answer with the reference (SPEC §5.3).
#pragma once

#include <optional>
#include <string>

#include "query/downsample.h"

namespace tidemark {

// `bound` is the sensor's compression deviation. With bound == 0 the answer
// must match the reference exactly. Otherwise counts must still be exact
// (rollups are built from raw readings at ingest), every value must be within
// `bound` of the reference value, and every timestamp must fall inside its
// bucket. Returns a description of the first difference, or nothing.
std::optional<std::string> compare_trend(const TrendResult& ref, const TrendResult& got, double bound);

}  // namespace tidemark
