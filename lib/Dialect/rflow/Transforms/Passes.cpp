//===- Passes.cpp - Rflow pass registration -------------------------------===//
//
// This file registers all transformation passes for the Rflow dialect.
// Each pass is implemented in its own dedicated source file:
//   - DumpReactors.cpp
//   - ReactorGraph.cpp
//   - DeadCodeElimination.cpp
//
//===----------------------------------------------------------------------===//

#include "reactorflow-mlir/Dialect/rflow/Transforms/Passes.h"

namespace mlir {
namespace rflow {

// Expand the generated per-pass registration functions at namespace scope.
// This must NOT be inside a function body.
#define GEN_PASS_REGISTRATION
#include "reactorflow-mlir/Dialect/rflow/Transforms/Passes.h.inc"

} // namespace rflow
} // namespace mlir