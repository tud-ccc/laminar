#ifndef RFLOW_TRANSFORMS_PASSES_H
#define RFLOW_TRANSFORMS_PASSES_H

#include "mlir/Pass/Pass.h"

namespace mlir {
namespace rflow {

//===----------------------------------------------------------------------===//
// Pass declarations
//===----------------------------------------------------------------------===//

std::unique_ptr<Pass> createDumpReactorsPass();
std::unique_ptr<Pass> createReactorGraphPass();
std::unique_ptr<Pass> createConnectionTypeCheckPass();
std::unique_ptr<Pass> createCyclicDependencyCheckPass();
std::unique_ptr<Pass> createDeadCodeEliminationPass();

//===----------------------------------------------------------------------===//
// Pass registration
//===----------------------------------------------------------------------===//

#define GEN_PASS_REGISTRATION
#include "reactorflow-mlir/Dialect/rflow/Transforms/Passes.h.inc"

} // namespace rflow
} // namespace mlir

#endif // RFLOW_TRANSFORMS_PASSES_H