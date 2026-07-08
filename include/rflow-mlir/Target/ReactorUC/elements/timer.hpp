//
// Created by tanneberger on 5/4/26.
//

#ifndef RFLOW_MLIR_TIMER_HPP
#define RFLOW_MLIR_TIMER_HPP

#include "../element_interface.hpp"
#include "../util/time.hpp"
#include "rflow-analysis/elements/reaction.hpp"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Target/ReactorUC/rflow_context.hpp"

#include <memory>

class CodeGenTimer : public CodeGenElementInterface {
private:
  mlir::rflow::TimerOp timer_op_;
  std::shared_ptr<RFlowContext> rflow_context_;
  std::string reactor_name_;
  std::string timer_name_;
  std::size_t effect_size_;
  std::size_t observers_size_;
  CodeGenTimeValue offset_;
  CodeGenTimeValue period_;

public:
  CodeGenTimer(mlir::rflow::TimerOp timer_op, const std::shared_ptr<RFlowContext>& rflow_context)
      : timer_op_(timer_op)
      , rflow_context_(rflow_context)
      , offset_(CodeGenTimeUnit(timer_op.getOffsetUnit()).emit_code(), timer_op.getOffset())
      , period_(CodeGenTimeUnit(timer_op.getPeriodUnit()).emit_code(), timer_op.getPeriod()) {
    auto parent_reactor = timer_op_.getParentOp<mlir::rflow::ReactorOp>();

    reactor_name_ = mlir::dyn_cast<mlir::NameLoc>(parent_reactor.getLoc()).getName().str();
    timer_name_ = mlir::dyn_cast<mlir::NameLoc>(timer_op_.getLoc()).getName().str();
    effect_size_ = mlir::rflow::analysis::countTimerEffects(timer_op_.getResult(), parent_reactor);
    observers_size_ = mlir::rflow::analysis::countTimerObservers(timer_op_.getResult(), parent_reactor);
  };

  auto generate_struct(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_constructor(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_instantiation(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_initialization(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
};

#endif // RFLOW_MLIR_TIMER_HPP
