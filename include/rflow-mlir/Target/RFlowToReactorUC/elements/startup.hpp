//
// Created by tanneberger on 5/4/26.
//

#ifndef RFLOW_MLIR_STARTUP_HPP
#define RFLOW_MLIR_STARTUP_HPP

#include "../element_interface.hpp"
#include "../util/time.hpp"
#include "rflow-mlir/Target/RFlowToReactorUC/rflow_context.hpp"
#include "rflow-analysis/elements/reaction.hpp"

#include <rflow-mlir/Dialect/RFlow/IR/RFlowOps.h>

#include <memory>

class CodeGenStartup : public CodeGenElementInterface {
private:
  mlir::rflow::StartupOp startup_op_;
  std::shared_ptr<RFlowContext> rflow_context_;
  std::string reactor_name_;
  std::size_t effect_size_;
  std::size_t observers_size_;

public:
  CodeGenStartup(mlir::rflow::StartupOp startup_op, const std::shared_ptr<RFlowContext>& rflow_context)
      : startup_op_(startup_op)
      , rflow_context_(rflow_context) {
    auto parent_reactor = startup_op_.getParentOp<mlir::rflow::ReactorOp>();
    reactor_name_ = parent_reactor.getName().str();
    effect_size_ = mlir::rflow::analysis::countStartupEffects(startup_op_.getResult(), parent_reactor);
    observers_size_ = 0; // TODO:
  };

  auto generate_struct(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_constructor(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_instantiation(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_initialization(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
};

#endif // RFLOW_MLIR_STARTUP_HPP
