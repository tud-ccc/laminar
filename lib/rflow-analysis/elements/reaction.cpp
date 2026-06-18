/// Analysis helpers for reaction elements.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#include "rflow-analysis/elements/reaction.hpp"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowTypes.h"

namespace mlir {
namespace rflow {
namespace analysis {

unsigned countTriggers(ReactionOp reaction) {
  unsigned count = 0;
  for (auto operand : reaction.getOperands()) {
    auto type = operand.getType();
    if (isa<InputType>(type) || isa<TimerType>(type) || isa<ActionType>(type) || isa<TriggerType>(type))
      count++;
  }
  return count;
}

unsigned countSources(ReactionOp reaction) {
  // Sources are the values the reaction writes or schedules: output ports
  // and scheduled actions, all declared in the reaction's `sources` group.
  return reaction.getSources().size();
}

unsigned countEffects(ReactionOp reaction) {
  // Effects are the same as triggers in this model
  return countTriggers(reaction);
}

unsigned countStartupEffects(mlir::Value startupVal, ReactorOp reactor) {
  unsigned count = 0;
  for (auto& op : reactor.getBody().front()) {
    auto reaction = dyn_cast<ReactionOp>(&op);
    if (!reaction)
      continue;
    for (auto operand : reaction.getSources()) {
      if (operand == startupVal) {
        count++;
        break;
      }
    }
  }
  return count;
}

unsigned countTimerEffects(mlir::Value timerVal, ReactorOp reactor) {
  unsigned count = 0;
  for (auto& op : reactor.getBody().front()) {
    auto reaction = dyn_cast<ReactionOp>(&op);
    if (!reaction)
      continue;
    for (auto operand : reaction.getSources()) {
      if (operand == timerVal) {
        count++;
        break;
      }
    }
  }
  return count;
}

unsigned countTimerObservers(mlir::Value timerVal, ReactorOp reactor) {
  unsigned count = 0;
  for (auto& op : reactor.getBody().front()) {
    auto reaction = dyn_cast<ReactionOp>(&op);
    if (!reaction)
      continue;
    for (auto operand : reaction.getObserves()) {
      if (operand == timerVal) {
        count++;
        break;
      }
    }
  }
  return count;
}

} // namespace analysis
} // namespace rflow
} // namespace mlir