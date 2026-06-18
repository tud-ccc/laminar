//
// Created by tanneberger on 5/4/26.
//

#include "rflow-mlir/Target/ReactorUC/elements/timer.hpp"

#include "llvm/Support/FormatVariadic.h"

auto CodeGenTimer::generate_struct(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  stream << llvm::formatv("LF_DEFINE_TIMER_STRUCT({0}, {1}, {2}, {3});\n", reactor_name_, timer_name_, effect_size_,
                          observers_size_);
  return mlir::success();
}

auto CodeGenTimer::generate_constructor(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  stream << llvm::formatv("LF_DEFINE_TIMER_CTOR({0}, {1}, {2}, {3});\n", reactor_name_, timer_name_, effect_size_,
                          observers_size_);
  return mlir::success();
}

auto CodeGenTimer::generate_instantiation(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  stream << llvm::formatv("LF_TIMER_INSTANCE({0}, {1});\n", reactor_name_, timer_name_);
  return mlir::success();
}

auto CodeGenTimer::generate_initialization(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  stream << llvm::formatv("LF_INITIALIZE_TIMER({0}, {1}, {2}, {3});\n", reactor_name_, timer_name_, offset_.emit_code(),
                          period_.emit_code());
  return mlir::success();
}
