/// Helpers for resolving TimerOp operands through the instance hierarchy.
///
/// @file

#include "laminar/Analysis/elements/timer.hpp"
#include "mlir/IR/Matchers.h"

namespace mlir::rflow::analysis {

int64_t resolveTimerOperand(mlir::Value value, const ReactorInstance& instance) {
  llvm::APInt constant;
  if (matchPattern(value, mlir::m_ConstantInt(&constant)))
    return constant.getSExtValue();

  if (auto block_arg = mlir::dyn_cast<mlir::BlockArgument>(value)) {
    auto instance_args = instance.current_instance().getArguments();
    auto arg_idx = block_arg.getArgNumber();
    if (arg_idx < instance_args.size()) {
      llvm::APInt param_constant;
      if (matchPattern(instance_args[arg_idx], mlir::m_ConstantInt(&param_constant)))
        return param_constant.getSExtValue();
    }
  }
  llvm_unreachable("timer operand must resolve to a compile-time constant");
}

int64_t resolveTimerOperand(mlir::Value value, mlir::rflow::InstanceOp instance_op) {
  llvm::APInt constant;
  if (matchPattern(value, mlir::m_ConstantInt(&constant)))
    return constant.getSExtValue();

  if (auto block_arg = mlir::dyn_cast<mlir::BlockArgument>(value)) {
    auto instance_args = instance_op.getArguments();
    auto arg_idx = block_arg.getArgNumber();
    if (arg_idx < instance_args.size()) {
      llvm::APInt param_constant;
      if (matchPattern(instance_args[arg_idx], mlir::m_ConstantInt(&param_constant)))
        return param_constant.getSExtValue();
    }
  }
  llvm_unreachable("timer operand must resolve to a compile-time constant");
}

} // namespace mlir::rflow::analysis
