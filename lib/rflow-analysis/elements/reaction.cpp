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
  unsigned count = 0;
  // Count rflow.output ops in the parent reactor that use this reaction's
  // results
  auto reactor = reaction->getParentOfType<ReactorOp>();
  if (!reactor)
    return 0;
  for (auto result : reaction.getResults()) {
    for (auto* user : result.getUsers())
      if (isa<OutputOp>(user))
        count++;
  }
  // Also count rflow.schedule uses within the reaction body
  reaction.getBody().walk([&](ScheduleOp schedule) { count++; });
  return count;
}

unsigned countEffects(ReactionOp reaction) {
  // Effects are the same as triggers in this model
  return countTriggers(reaction);
}

} // namespace analysis
} // namespace rflow
} // namespace mlir