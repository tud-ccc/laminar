//
// Created by tanneberger on 5/4/26.
//

#include "rflow-mlir/Target/RFlowToReactorUC/elements/startup.hpp"

#include "llvm/Support/FormatVariadic.h"

#include <iostream>

auto CodeGenStartup::generate_struct(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  stream << llvm::formatv("LF_DEFINE_STARTUP_STRUCT(Reactor_{0}, {1}, {2});\n", reactor_name_, effect_size_,
                          observers_size_);
  return mlir::success();
}

auto CodeGenStartup::generate_constructor(llvm::raw_ostream& stream) -> mlir::LogicalResult {

  stream << llvm::formatv("LF_DEFINE_STARTUP_CTOR(Reactor_{0});\n", reactor_name_);
  return mlir::success();
}

auto CodeGenStartup::generate_instantiation(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  stream << llvm::formatv("LF_STARTUP_INSTANCE(Reactor_{0});\n", reactor_name_);
  return mlir::success();
}

auto CodeGenStartup::generate_initialization(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  stream << llvm::formatv("LF_INITIALIZE_STARTUP(Reactor_{0});\n", reactor_name_);
  return mlir::success();
}
