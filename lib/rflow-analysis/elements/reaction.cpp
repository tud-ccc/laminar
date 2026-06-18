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

unsigned countSources(ReactionOp reaction) {
  // Sources are the values that trigger this reaction.
  return reaction.getSources().size();
}

unsigned countEffects(ReactionOp reaction) {
  // Effects are the values this reaction produces or triggers.
  return reaction.getEffects().size();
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

unsigned countPrecedingReactions(ReactionOp reaction, ReactorOp reactor) {
  unsigned count = 0;
  for (auto& op : reactor.getBody().front()) {
    if (&op == reaction.getOperation())
      break;
    if (isa<ReactionOp>(&op))
      count++;
  }
  return count;
}

} // namespace analysis
} // namespace rflow
} // namespace mlir
