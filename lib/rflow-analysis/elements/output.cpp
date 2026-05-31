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
  unsigned count = 0;
  for (auto& op : reactor.getBody().front()) {
    auto outputOp = dyn_cast<OutputOp>(&op);
    if (!outputOp)
      continue;
    if (outputOp.getPort() == outputPort) {
      // Check if the value written to this port comes from a reaction
      auto val = outputOp.getValue();
      if (val.getDefiningOp() && isa<ReactionOp>(val.getDefiningOp()))
        count++;
    }
  }
  return count;
}

} // namespace analysis
} // namespace rflow
} // namespace mlir