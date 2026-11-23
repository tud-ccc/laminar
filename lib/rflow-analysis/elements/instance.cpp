/// Analysis helpers for action elements.
///
///  @file
///  @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#include "rflow-analysis/elements/instance.hpp"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowTypes.h"

namespace mlir {
namespace rflow {
namespace analysis {

unsigned countContainedReactions(InstanceOp instance_op, const ModuleOp& module_op) {
  std::size_t count = 0;
  auto target_reference = instance_op.getReactorTypeAttr();
  mlir::SymbolTable symbolTable(module_op);
  mlir::Operation* resolvedOp = symbolTable.lookup(target_reference.getValue());

  if (auto reactor_op = llvm::dyn_cast_or_null<mlir::rflow::ReactorOp>(resolvedOp)) {
    for (auto& operation : reactor_op.getOps()) {
      if (auto child_instance_op = llvm::dyn_cast_or_null<mlir::rflow::InstanceOp>(operation)) {
        // Every member of a bank has its own reactions, as for events below.
        count +=
            unsigned(child_instance_op.getWidth().value_or(1)) * countContainedReactions(child_instance_op, module_op);
      }
      if (auto reaction_op = llvm::dyn_cast_or_null<mlir::rflow::ReactionOp>(operation)) {
        count++;
      }
    }
  }
  return count;
}

unsigned countContainedEvents(InstanceOp instance_op, const ModuleOp& module_op) {
  std::size_t count = 0;
  auto target_reference = instance_op.getReactorTypeAttr();
  mlir::SymbolTable symbolTable(module_op);
  mlir::Operation* resolvedOp = symbolTable.lookup(target_reference.getValue());

  if (auto reactor_op = llvm::dyn_cast_or_null<mlir::rflow::ReactorOp>(resolvedOp)) {
    for (auto& operation : reactor_op.getOps()) {
      if (auto child_instance_op = llvm::dyn_cast_or_null<mlir::rflow::InstanceOp>(operation)) {
        if (auto width = child_instance_op.getWidth())
          count += unsigned(*width) * countContainedEvents(child_instance_op, module_op);
        else
          count += countContainedEvents(child_instance_op, module_op);
      }
      if (auto action_op = llvm::dyn_cast_or_null<mlir::rflow::ActionOp>(operation)) {
        count += action_op.getMaxPendingEvents().value_or(1);
      }
      if (auto _ = llvm::dyn_cast_or_null<mlir::rflow::TimerOp>(operation)) {
        count += 1;
      }
      if (auto connect_op = llvm::dyn_cast_or_null<mlir::rflow::ConnectOp>(operation)) {
        count += connect_op.getBuffer().value_or(0);
        count += 2; // BASE_NUMBER_OF_EVENTS = 2
      }
      if (auto _ = llvm::dyn_cast_or_null<mlir::rflow::StartupOp>(operation)) {
        count += 1;
      }
    }
  }
  return count;
}

} // namespace analysis
} // namespace rflow
} // namespace mlir
