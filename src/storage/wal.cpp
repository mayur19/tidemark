#include "storage/wal.h"

#include "common/notimpl.h"

namespace tidemark {

std::unique_ptr<Wal> Wal::open(const std::string& dir) {
  (void)dir;
  throw NotImplemented("TM-201", "write-ahead log segments");
}

}  // namespace tidemark
