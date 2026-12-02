// Minimal test registry: TEST(name) { ... } with CHECK and CHECK_EQ.
#pragma once

#include <functional>
#include <sstream>
#include <string>
#include <vector>

struct TestCase {
  const char* name;
  std::function<void()> fn;
};

std::vector<TestCase>& registry();
void record_failure(const char* file, int line, const std::string& msg);

struct Registrar {
  Registrar(const char* name, std::function<void()> fn) { registry().push_back({name, std::move(fn)}); }
};

#define TM_CAT2(a, b) a##b
#define TM_CAT(a, b) TM_CAT2(a, b)
#define TEST(name)                                                  \
  static void name();                                               \
  static Registrar TM_CAT(reg_, name)(#name, name);                 \
  static void name()

#define CHECK(cond)                                                 \
  do {                                                              \
    if (!(cond)) record_failure(__FILE__, __LINE__, "CHECK(" #cond ")"); \
  } while (0)

#define CHECK_EQ(a, b)                                                       \
  do {                                                                       \
    auto va_ = (a);                                                          \
    auto vb_ = (b);                                                          \
    if (!(va_ == vb_)) {                                                     \
      std::ostringstream os_;                                                \
      os_.precision(17);                                                     \
      os_ << #a " == " #b " (" << va_ << " vs " << vb_ << ")";               \
      record_failure(__FILE__, __LINE__, os_.str());                         \
    }                                                                        \
  } while (0)
