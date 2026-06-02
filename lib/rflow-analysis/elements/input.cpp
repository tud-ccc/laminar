/// Analysis helpers for input port elements.
///
///  @file
///  @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#include "rflow-analysis/elements/input.hpp"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowTypes.h"

namespace mlir {
namespace rflow {
namespace analysis {

unsigned countInputEffects(mlir::Value inputPort, ReactorOp reactor) {
  unsigned count = 0;
  for (auto& op : reactor.getBody().front()) {
    auto reaction = dyn_cast<ReactionOp>(&op);
    if (!reaction)
      continue;
    for (auto operand : reaction.getTriggers()) {
      if (operand == inputPort && isa<InputType>(operand.getType())) {
        count++;
        break;
      }
    }
  }
  return count;
}

unsigned countInputConnectionsOut(mlir::Value inputPort, ReactorOp reactor) {
  auto blockArg = dyn_cast<mlir::BlockArgument>(inputPort);
  if (!blockArg)
    return 0;
  unsigned inputPortIndex = blockArg.getArgNumber();
  unsigned count = 0;
  for (auto& op : reactor.getBody().front()) {
    auto conn = dyn_cast<ConnectOp>(&op);
    if (!conn)
      continue;
    if (conn.getSourceInstance() == "self" && static_cast<unsigned>(conn.getSourcePort()) == inputPortIndex)
      count++;
  }
  return count;
}

unsigned countInputObservers(mlir::Value inputPort, ReactorOp reactor) {
  unsigned count = 0;
  for (auto& op : reactor.getBody().front()) {
    auto reaction = dyn_cast<ReactionOp>(&op);
    if (!reaction)
      continue;
    for (auto operand : reaction.getObserves()) {
      if (operand == inputPort && isa<InputType>(operand.getType())) {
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