// Every unbuilt part must fail loudly and name its task.
#include <string>

#include "check.h"
#include "common/notimpl.h"
#include "compress/compress.h"
#include "rollup/rollup.h"
#include "storage/block.h"
#include "storage/store.h"
#include "storage/wal.h"

using namespace tidemark;

namespace {

template <typename F>
std::string task_of(F&& f) {
  try {
    f();
  } catch (const NotImplemented& e) {
    return e.task();
  }
  return "";
}

}  // namespace

TEST(stubs_name_their_tasks) {
  std::vector<Point> pts = {{0, 1}};
  std::vector<uint8_t> bytes;
  CHECK_EQ(task_of([&] { compress_series(pts, {1, Interp::Linear, 1}); }), std::string("TM-302"));
  CHECK_EQ(task_of([&] { compress_series(pts, {1, Interp::Step, 1}); }), std::string("TM-303"));
  CHECK_EQ(task_of([&] { StreamCompressor c({1, Interp::Linear, 1}); c.push(pts[0], pts); }), std::string("TM-304"));
  CHECK_EQ(task_of([&] { encode_block(0, pts, bytes); }), std::string("TM-401"));
  CHECK_EQ(task_of([&] { decode_block(bytes.data(), 0, pts); }), std::string("TM-404"));
  CHECK_EQ(task_of([&] { Wal::open("unused"); }), std::string("TM-201"));
  CHECK_EQ(task_of([&] { Store::open("unused", StoreOptions{}); }), std::string("TM-501"));
  CHECK_EQ(task_of([&] { RollupBuilder(0).add(pts[0]); }), std::string("TM-701"));
}
