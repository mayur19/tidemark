#include "storage/store.h"

#include "common/notimpl.h"

namespace tidemark {

std::unique_ptr<Store> Store::open(const std::string& dir, const StoreOptions& opts) {
  (void)dir;
  (void)opts;
  throw NotImplemented("TM-501", "store directory layout and open");
}

}  // namespace tidemark
