// Tiny "--key value" / "--flag" argument reader for the command-line tools.
#pragma once

#include <cstdlib>
#include <map>
#include <string>

namespace tidemark {

class Args {
 public:
  Args(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
      std::string a = argv[i];
      if (a.rfind("--", 0) != 0) continue;
      std::string key = a.substr(2);
      if (i + 1 < argc && std::string(argv[i + 1]).rfind("--", 0) != 0) values_[key] = argv[++i];
      else values_[key] = "";
    }
  }
  bool has(const std::string& k) const { return values_.count(k) > 0; }
  std::string get(const std::string& k, const std::string& def) const {
    auto it = values_.find(k);
    return it == values_.end() ? def : it->second;
  }
  long long num(const std::string& k, long long def) const {
    auto it = values_.find(k);
    return it == values_.end() ? def : std::atoll(it->second.c_str());
  }

 private:
  std::map<std::string, std::string> values_;
};

}  // namespace tidemark
