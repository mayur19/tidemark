#include "rollup/rollup.h"

#include "common/notimpl.h"

namespace tidemark {

RollupBuilder::RollupBuilder(int level) : level_(level) {}

void RollupBuilder::add(const Point&) { throw NotImplemented("TM-701", "rollup cell builder"); }

std::vector<RollupCell> RollupBuilder::take_sealed() { throw NotImplemented("TM-702", "rollup sealing"); }

void RollupBuilder::amend_late(const Point&, RollupCell&) {
  throw NotImplemented("TM-705", "late data amendments to sealed rollups");
}

}  // namespace tidemark
