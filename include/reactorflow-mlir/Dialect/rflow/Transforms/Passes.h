/// Declaration of the rflow dialect transformation passes.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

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

} // namespace rflow
} // namespace mlir

#endif // RFLOW_TRANSFORMS_PASSES_H