#include "storage/block.h"

#include "common/notimpl.h"

namespace tidemark {

void encode_block(uint32_t, const std::vector<Point>&, std::vector<uint8_t>&) {
  throw NotImplemented("TM-401", "block encoder");
}

BlockHeader decode_block(const uint8_t*, size_t, std::vector<Point>&) {
  throw NotImplemented("TM-404", "block decoder");
}

}  // namespace tidemark
