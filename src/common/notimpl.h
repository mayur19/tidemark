// Stubs throw NotImplemented with the task that will replace them, so every
// runner can say which task is blocking which check.
#pragma once

#include <stdexcept>
#include <string>
#include <utility>

namespace tidemark {

class NotImplemented : public std::runtime_error {
 public:
  NotImplemented(std::string task, const std::string& what)
      : std::runtime_error("not implemented: " + what + " (" + task + ")"),
        task_(std::move(task)) {}

  const std::string& task() const { return task_; }

 private:
  std::string task_;
};

}  // namespace tidemark
