// Write-ahead log (SPEC §6.1). Batches are logged before they are
// acknowledged; group commit keeps the fsync rate bounded.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace tidemark {

class Wal {
 public:
  static std::unique_ptr<Wal> open(const std::string& dir);
  virtual ~Wal() = default;

  // Appends one encoded batch; returns its log sequence number.
  virtual uint64_t append(const std::vector<uint8_t>& batch) = 0;
  // Returns once everything up to `lsn` is durable.
  virtual void sync(uint64_t lsn) = 0;
  // Replays every intact batch after `from_lsn`, stopping at the first torn record.
  virtual void replay(uint64_t from_lsn, const std::function<void(uint64_t, const std::vector<uint8_t>&)>& fn) = 0;
  // Drops log files wholly before `lsn` (after a checkpoint).
  virtual void truncate(uint64_t lsn) = 0;
};

}  // namespace tidemark
