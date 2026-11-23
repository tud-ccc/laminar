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
    if (isa<StartupOp>(defOp))
      return "startup";
    if (isa<ShutdownOp>(defOp))
      return "shutdown";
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
  // Sources are the values that activate this reaction.
  return reaction.getSources().size();
}

unsigned countEffects(ReactionOp reaction) {
  // Effects are the values this reaction produces.
  return reaction.getEffects().size();
}

auto getTimerSources(ReactionOp reaction_op) -> std::vector<TimerOp> {
  std::vector<TimerOp> timer_sources;
  auto sources = reaction_op.getSources();
  auto source_types = reaction_op.getSourcetypes();
  for (auto [src_attr, src_val] : llvm::zip(sources, source_types)) {
    auto src_type = src_val.getType();
    if (isa<mlir::rflow::TimerType>(src_type)) {
      auto timer_op = llvm::dyn_cast<TimerOp>(src_val.getDefiningOp());
      timer_sources.push_back(timer_op);
    }
  }
  return timer_sources;
}

unsigned countStartupEffects(mlir::Value startupVal, ReactorOp reactor) {
  unsigned count = 0;
  auto startupName = getValueName(startupVal);
  for (auto& op : reactor.getBody().front()) {
    auto reaction = dyn_cast<ReactionOp>(&op);
    if (!reaction)
      continue;
    if (containsName(reaction.getSources(), startupName))
      count++;
  }
  return count;
}

unsigned countShutdownEffects(mlir::Value shutdownVal, ReactorOp reactor) {
  unsigned count = 0;
  auto shutdownName = getValueName(shutdownVal);
  for (auto& op : reactor.getBody().front()) {
    auto reaction = dyn_cast<ReactionOp>(&op);
    if (!reaction)
      continue;
    if (containsName(reaction.getSources(), shutdownName))
      count++;
  }
  return count;
}

unsigned countShutdownObservers(mlir::Value shutdownVal, ReactorOp reactor) {
  unsigned count = 0;
  auto shutdownName = getValueName(shutdownVal);
  for (auto& op : reactor.getBody().front()) {
    auto reaction = dyn_cast<ReactionOp>(&op);
    if (!reaction)
      continue;
    if (containsName(reaction.getObservers(), shutdownName))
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
    if (containsName(reaction.getSources(), timerName))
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
    if (containsName(reaction.getObservers(), timerName))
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

GetPortOp getChildPort(mlir::Value value) { return value.getDefiningOp<GetPortOp>(); }

unsigned countChildPortReactions(InstanceOp instance, unsigned port, bool isOutput, ReactionRole role) {
  auto refersToPort = [&](mlir::Value value) {
    auto get_port = getChildPort(value);
    return get_port && get_port.getInstance() == instance.getResult() && get_port.getPort() == port &&
           get_port.getIsoutput() == isOutput;
  };
  unsigned count = 0;
  for (auto& op : *instance->getBlock()) {
    auto reaction = dyn_cast<ReactionOp>(&op);
    if (!reaction)
      continue;
    auto operands = role == ReactionRole::Source     ? reaction.getSourcetypes()
                    : role == ReactionRole::Observer ? reaction.getObservertypes()
                                                     : reaction.getEffecttypes();
    if (llvm::any_of(operands, refersToPort))
      count++;
  }
  return count;
}

} // namespace analysis
} // namespace rflow
} // namespace mlir
