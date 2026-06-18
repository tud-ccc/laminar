/// Analysis helpers for output port elements.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#include "rflow-analysis/elements/output.hpp"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowTypes.h"

namespace mlir {
namespace rflow {
namespace analysis {

unsigned countOutputSources(mlir::Value outputPort, ReactorOp reactor) {
  // An output port's "sources" = reactions that write to it.
  // This is a component-level source relation, not the reaction's `sources`
  // operand group.
  // In the store-to-port model, a reaction declares the output port in its
  // `effects` group and writes it with rflow.store inside the body.
  unsigned count = 0;
  for (auto& op : reactor.getBody().front()) {
    auto reaction = dyn_cast<ReactionOp>(&op);
    if (!reaction)
      continue;
    for (auto operand : reaction.getEffects()) {
      if (operand == outputPort) {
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
