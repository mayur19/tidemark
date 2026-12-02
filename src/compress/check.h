// The compression checker (SPEC §4.2). It is the definition of "correct": a
// compressor passes only if every rule here holds for every reading.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "compress/compress.h"

namespace tidemark {

struct CheckReport {
  bool ok = true;
  uint64_t original = 0;
  uint64_t kept = 0;
  uint64_t violations = 0;
  double worst = 0;         // largest deviation seen, engineering units
  std::string first_error;  // first rule broken, empty when ok

  double ratio() const { return kept == 0 ? 0 : static_cast<double>(original) / static_cast<double>(kept); }
};

// Reads the kept series back at time t: linear or step between the kept
// neighbours. Returns false outside the kept range or next to a bad point.
// (Gaps need no special case here: rule 2 keeps both points around every gap,
// so a dropped reading never sits between kept points that straddle one.)
bool reconstruct(const std::vector<Point>& kept, const CompressParams& p, int64_t t, double* out);

CheckReport check_compression(const std::vector<Point>& original, const std::vector<Point>& kept,
                              const CompressParams& p);

}  // namespace tidemark
