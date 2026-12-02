cmake_minimum_required(VERSION 3.20)
project(tidemark CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# The generator and the reference code must produce bit-identical doubles on
# every machine, so fused multiply-add contraction is switched off everywhere.
add_compile_options(-Wall -Wextra -ffp-contract=off)

add_library(tmcore STATIC
  src/common/crc32c.cpp
  src/common/json.cpp
  src/point/point.cpp
  src/gen/profile.cpp
  src/gen/signal.cpp
  src/query/downsample.cpp
  src/query/compare.cpp
  src/compress/compress.cpp
  src/compress/check.cpp
  src/storage/block.cpp
  src/storage/wal.cpp
  src/storage/store.cpp
  src/rollup/rollup.cpp
  src/server/http.cpp
)
target_include_directories(tmcore PUBLIC src)

add_executable(tm_tests
  tests/test_main.cpp
  tests/test_point.cpp
  tests/test_gen.cpp
  tests/test_downsample.cpp
  tests/test_check.cpp
  tests/test_stubs.cpp
)
target_link_libraries(tm_tests tmcore)
target_compile_definitions(tm_tests PRIVATE TM_SOURCE_DIR="${CMAKE_SOURCE_DIR}")

foreach(tool tmgen tmcompress tmtrend tmbench tidemarkd)
  add_executable(${tool} tools/${tool}.cpp)
  target_link_libraries(${tool} tmcore)
  target_compile_definitions(${tool} PRIVATE TM_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
endforeach()

find_package(Threads REQUIRED)
target_link_libraries(tmbench Threads::Threads)

enable_testing()
add_test(NAME unit COMMAND tm_tests)
