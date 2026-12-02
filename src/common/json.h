// A small JSON reader for the budgets file and fixtures. It accepts standard
// JSON only and keeps numbers as doubles.
#pragma once

#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace tidemark::json {

struct Value {
  enum class Kind { Null, Bool, Number, String, Array, Object };
  Kind kind = Kind::Null;
  bool b = false;
  double num = 0;
  std::string str;
  std::vector<Value> arr;
  std::map<std::string, Value> obj;

  bool has(const std::string& k) const { return kind == Kind::Object && obj.count(k) > 0; }
  const Value& at(const std::string& k) const;
  double number(const std::string& k) const { return at(k).num; }
  const std::string& string(const std::string& k) const { return at(k).str; }
};

struct ParseError : std::runtime_error {
  using std::runtime_error::runtime_error;
};

Value parse(const std::string& text);
Value parse_file(const std::string& path);

// Escapes a string for output inside double quotes.
std::string escape(const std::string& s);

}  // namespace tidemark::json
