//
// Created by tanneberger on 5/24/26.
//

#ifndef RFLOW_MLIR_TIME_HPP
#define RFLOW_MLIR_TIME_HPP

#include <format>
#include <string>

class CodeGenTimeValue {
private:
  std::size_t value_ns_ = 0;

public:
  explicit CodeGenTimeValue(std::size_t value_ns)
      : value_ns_(value_ns) {}

  auto emit_code() const -> std::string { return std::format("{}", value_ns_); }
};

#endif // RFLOW_MLIR_TIME_HPP
