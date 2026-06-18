/// Analysis helpers for action elements.
///
///  @file
///  @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#include "rflow-analysis/elements/action.hpp"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowTypes.h"

namespace mlir {
namespace rflow {
namespace analysis {

unsigned countActionEffects(mlir::Value actionVal, ReactorOp reactor) {
  // An action's effects are reactions triggered by this action.
  // The action appears in a reaction's `sources` group.
  unsigned count = 0;
  for (auto& op : reactor.getBody().front()) {
    auto reaction = dyn_cast<ReactionOp>(&op);
    if (!reaction)
      continue;
    for (auto operand : reaction.getSources()) {
      if (operand == actionVal) {
        count++;
        break;
      }
    }
  }
  return count;
}

unsigned countActionSources(mlir::Value actionVal, ReactorOp reactor) {
  // An action's sources are reactions that schedule this action.
  // This is a component-level source relation, not the reaction's `sources`
  // operand group.
  // The action appears in a reaction's `effects` group.
  unsigned count = 0;
  for (auto& op : reactor.getBody().front()) {
    auto reaction = dyn_cast<ReactionOp>(&op);
    if (!reaction)
      continue;
    for (auto operand : reaction.getEffects()) {
      if (operand == actionVal) {
        count++;
        break;
      }
    }
  }
  return count;
}

unsigned countActionObservers(mlir::Value actionVal, ReactorOp reactor) {
  // An action's "observers" = reactions that READ the action without being
  // triggered by it. The action appears in a reaction's `observes` group.
  unsigned count = 0;
  for (auto& op : reactor.getBody().front()) {
    auto reaction = dyn_cast<ReactionOp>(&op);
    if (!reaction)
      continue;
    for (auto operand : reaction.getObserves()) {
      if (operand == actionVal) {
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
