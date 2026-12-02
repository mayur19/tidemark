#include <cstdio>

#include "check.h"

namespace {
int g_failures = 0;
}

std::vector<TestCase>& registry() {
  static std::vector<TestCase> r;
  return r;
}

void record_failure(const char* file, int line, const std::string& msg) {
  ++g_failures;
  std::printf("    %s:%d: %s\n", file, line, msg.c_str());
}

int main() {
  int failed_tests = 0;
  for (const TestCase& t : registry()) {
    int before = g_failures;
    try {
      t.fn();
    } catch (const std::exception& e) {
      record_failure(t.name, 0, std::string("uncaught exception: ") + e.what());
    }
    bool ok = g_failures == before;
    if (!ok) ++failed_tests;
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", t.name);
  }
  std::printf("%zu tests, %d failed\n", registry().size(), failed_tests);
  return failed_tests == 0 ? 0 : 1;
}
