//
// Created by tanneberger on 5/4/26.
//

#include "rflow-mlir/Target/RFlowToReactorUC/elements/timer.hpp"

#include "mlir/IR/Matchers.h"
#include "llvm/Support/ErrorHandling.h"
#include "llvm/Support/FormatVariadic.h"

auto CodeGenTimer::get_time_expression(mlir::Value value) -> CodeGenTimeValue {
  llvm::APInt constant;
  if (mlir::matchPattern(value, mlir::m_ConstantInt(&constant)))
    return CodeGenTimeValue(std::to_string(constant.getSExtValue()));

  if (mlir::dyn_cast<mlir::BlockArgument>(value) || value.getDefiningOp<mlir::rflow::ParameterOp>()) {
    if (auto nameLoc = mlir::dyn_cast<mlir::NameLoc>(value.getLoc()))
      return CodeGenTimeValue(llvm::formatv("self->{0}", nameLoc.getName()).str());
  }

  llvm::report_fatal_error("timer offset and period must be constants or named reactor parameters");
}

auto CodeGenTimer::generate_struct(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  stream << llvm::formatv("LF_DEFINE_TIMER_STRUCT(Reactor_{0}, {1}, {2}, {3});\n", reactor_name_, timer_name_,
                          effect_size_, observers_size_);
  return mlir::success();
}

auto CodeGenTimer::generate_constructor(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  stream << llvm::formatv("LF_DEFINE_TIMER_CTOR(Reactor_{0}, {1}, {2}, {3});\n", reactor_name_, timer_name_,
                          effect_size_, observers_size_);
  return mlir::success();
}

auto CodeGenTimer::generate_instantiation(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  stream << llvm::formatv("LF_TIMER_INSTANCE(Reactor_{0}, {1});\n", reactor_name_, timer_name_);
  return mlir::success();
}

auto CodeGenTimer::generate_initialization(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  stream << llvm::formatv("LF_INITIALIZE_TIMER(Reactor_{0}, {1}, {2}, {3});\n", reactor_name_, timer_name_,
                          offset_.emit_code(), period_.emit_code());
  return mlir::success();
}
