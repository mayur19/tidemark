#include "compress/compress.h"

#include "common/notimpl.h"

namespace tidemark {

std::vector<Point> compress_series(const std::vector<Point>& in, const CompressParams& p) {
  (void)in;
  if (p.interp == Interp::Step) throw NotImplemented("TM-303", "change-band compression for step sensors");
  throw NotImplemented("TM-302", "slope-corridor compression for linear sensors");
}

StreamCompressor::StreamCompressor(const CompressParams& p) : params_(p) {}

void StreamCompressor::push(const Point& p, std::vector<Point>& kept) {
  (void)p;
  (void)kept;
  throw NotImplemented("TM-304", "streaming compressor");
}

void StreamCompressor::finish(std::vector<Point>& kept) {
  (void)kept;
  throw NotImplemented("TM-304", "streaming compressor");
}

}  // namespace tidemark
