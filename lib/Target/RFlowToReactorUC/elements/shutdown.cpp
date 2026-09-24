#include "rflow-mlir/Target/RFlowToReactorUC/elements/shutdown.hpp"

#include "llvm/Support/FormatVariadic.h"

auto CodeGenShutdown::generate_struct(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  stream << llvm::formatv("LF_DEFINE_SHUTDOWN_STRUCT(Reactor_{0}, {1}, {2});\n", reactor_name_, effect_size_,
                          observers_size_);
  return mlir::success();
}

auto CodeGenShutdown::generate_constructor(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  stream << llvm::formatv("LF_DEFINE_SHUTDOWN_CTOR(Reactor_{0});\n", reactor_name_);
  return mlir::success();
}

auto CodeGenShutdown::generate_instantiation(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  stream << llvm::formatv("LF_SHUTDOWN_INSTANCE(Reactor_{0});\n", reactor_name_);
  return mlir::success();
}

auto CodeGenShutdown::generate_initialization(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  stream << llvm::formatv("LF_INITIALIZE_SHUTDOWN(Reactor_{0});\n", reactor_name_);
  return mlir::success();
}
