//
// Created by tanneberger on 5/4/26.
//

#include "rflow-mlir/Target/RFlowToReactorUC/elements/state.hpp"

#include "llvm/Support/FormatVariadic.h"

auto CodeGenState::generate_struct(llvm::raw_ostream& stream) -> mlir::LogicalResult { return mlir::success(); }

auto CodeGenState::generate_constructor(llvm::raw_ostream& stream) -> mlir::LogicalResult { return mlir::success(); }

auto CodeGenState::generate_instantiation(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  stream << llvm::formatv("{0} {1};\n", data_type_, state_name_);
  return mlir::success();
}

auto CodeGenState::generate_initialization(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  if (initial_value_.has_value()) {

    stream << llvm::formatv("self->{0} = {1};\n", state_name_, initial_value_.value());
  }
  return mlir::success();
}
