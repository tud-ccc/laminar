/// Analysis helpers for reactor elements.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#include "rflow-analysis/elements/reactor.hpp"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowTypes.h"

namespace mlir {
namespace rflow {
namespace analysis {

unsigned countInstances(ReactorOp reactor_op) {
  std::size_t count = 0;
  for (auto& operation : reactor_op.getOps()) {
    if (auto instance_op = llvm::dyn_cast_or_null<mlir::rflow::InstanceOp>(operation)) {
      count++;
    }
  }
  return count;
}

} // namespace analysis
} // namespace rflow
} // namespace mlir