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

} // namespace analysis
} // namespace rflow
} // namespace mlir