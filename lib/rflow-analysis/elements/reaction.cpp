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

static llvm::StringRef getValueName(mlir::Value value) {
  if (auto blockArg = dyn_cast<mlir::BlockArgument>(value)) {
    auto* parentOp = blockArg.getOwner()->getParentOp();
    if (auto reactor = dyn_cast<ReactorOp>(parentOp)) {
      unsigned argIndex = blockArg.getArgNumber();
      auto inputNames = reactor.getInputNames();
      if (argIndex < inputNames.size())
        return cast<StringAttr>(inputNames[argIndex]).getValue();
      unsigned outputIndex = argIndex - static_cast<unsigned>(inputNames.size());
      auto outputNames = reactor.getOutputNames();
      if (outputIndex < outputNames.size())
        return cast<StringAttr>(outputNames[outputIndex]).getValue();
    }
  }
  if (auto* defOp = value.getDefiningOp()) {
    if (auto nameLoc = dyn_cast<NameLoc>(defOp->getLoc()))
      return nameLoc.getName().getValue();
  }
  return {};
}

static bool containsName(ArrayAttr names, llvm::StringRef name) {
  return llvm::any_of(names, [&](Attribute attr) {
    auto stringAttr = dyn_cast<StringAttr>(attr);
    return stringAttr && stringAttr.getValue() == name;
  });
}

unsigned countSources(ReactionOp reaction) {
  // Sources are the values that trigger this reaction.
  return reaction.getTriggers().size();
}

unsigned countEffects(ReactionOp reaction) {
  // Effects are the values this reaction produces or triggers.
  return reaction.getSources().size();
}

unsigned countStartupEffects(mlir::Value startupVal, ReactorOp reactor) {
  unsigned count = 0;
  auto startupName = getValueName(startupVal);
  for (auto& op : reactor.getBody().front()) {
    auto reaction = dyn_cast<ReactionOp>(&op);
    if (!reaction)
      continue;
    if (containsName(reaction.getTriggers(), startupName))
      count++;
  }
  return count;
}

unsigned countTimerEffects(mlir::Value timerVal, ReactorOp reactor) {
  unsigned count = 0;
  auto timerName = getValueName(timerVal);
  for (auto& op : reactor.getBody().front()) {
    auto reaction = dyn_cast<ReactionOp>(&op);
    if (!reaction)
      continue;
    if (containsName(reaction.getTriggers(), timerName))
      count++;
  }
  return count;
}

unsigned countTimerObservers(mlir::Value timerVal, ReactorOp reactor) {
  unsigned count = 0;
  auto timerName = getValueName(timerVal);
  for (auto& op : reactor.getBody().front()) {
    auto reaction = dyn_cast<ReactionOp>(&op);
    if (!reaction)
      continue;
    if (containsName(reaction.getObserves(), timerName))
      count++;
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
