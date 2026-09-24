#ifndef RFLOW_MLIR_SHUTDOWN_HPP
#define RFLOW_MLIR_SHUTDOWN_HPP

#include "../element_interface.hpp"
#include "rflow-analysis/elements/reaction.hpp"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Target/RFlowToReactorUC/rflow_context.hpp"

#include <memory>

class CodeGenShutdown : public CodeGenElementInterface {
private:
  mlir::rflow::ShutdownOp shutdown_op_;
  std::shared_ptr<RFlowContext> rflow_context_;
  std::string reactor_name_;
  std::size_t effect_size_;
  std::size_t observers_size_;

public:
  CodeGenShutdown(mlir::rflow::ShutdownOp shutdown_op, const std::shared_ptr<RFlowContext>& rflow_context)
      : shutdown_op_(shutdown_op)
      , rflow_context_(rflow_context) {
    auto parent_reactor = shutdown_op_.getParentOp<mlir::rflow::ReactorOp>();
    reactor_name_ = parent_reactor.getName().str();
    effect_size_ = mlir::rflow::analysis::countShutdownEffects(shutdown_op_.getResult(), parent_reactor);
    observers_size_ = mlir::rflow::analysis::countShutdownObservers(shutdown_op_.getResult(), parent_reactor);
  }

  auto generate_struct(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_constructor(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_instantiation(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_initialization(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
};

#endif // RFLOW_MLIR_SHUTDOWN_HPP
