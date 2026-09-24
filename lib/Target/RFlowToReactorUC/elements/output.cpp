//
// Created by tanneberger on 5/4/26.
//

#include "rflow-mlir/Target/RFlowToReactorUC/elements/output.hpp"

#include "llvm/Support/FormatVariadic.h"

auto CodeGenOutput::generate_struct(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  stream << llvm::formatv("LF_DEFINE_OUTPUT_STRUCT(Reactor_{0}, {1}, {2}, {3});\n", reactor_name_, output_name_,
                          sources_size_, data_type_);
  return mlir::success();
}

auto CodeGenOutput::generate_constructor(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  stream << llvm::formatv("LF_DEFINE_OUTPUT_CTOR(Reactor_{0}, {1}, {2});\n", reactor_name_, output_name_,
                          sources_size_);
  return mlir::success();
}

auto CodeGenOutput::generate_instantiation(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  stream << llvm::formatv("LF_PORT_INSTANCE(Reactor_{0}, {1}, {2});\n", reactor_name_, output_name_, port_width_);
  return mlir::success();
}

auto CodeGenOutput::generate_initialization(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  stream << llvm::formatv("LF_INITIALIZE_OUTPUT(Reactor_{0}, {1}, {2}, _{1}_external);\n", reactor_name_, output_name_,
                          port_width_);
  return mlir::success();
}
