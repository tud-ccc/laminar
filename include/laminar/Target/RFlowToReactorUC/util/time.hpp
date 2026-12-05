//
// Created by tanneberger on 5/24/26.
//

#ifndef RFLOW_MLIR_TIME_HPP
#define RFLOW_MLIR_TIME_HPP

#include <string>
#include <utility>

class CodeGenTimeValue {
private:
  std::string expression_;

public:
  explicit CodeGenTimeValue(std::size_t value_ns)
      : expression_(std::to_string(value_ns)) {}

  explicit CodeGenTimeValue(std::string expression)
      : expression_(std::move(expression)) {}

  auto emit_code() const -> const std::string& { return expression_; }
};

#endif // RFLOW_MLIR_TIME_HPP
