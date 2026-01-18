#ifndef LF_TRANSFORMS_PASSES_H
#define LF_TRANSFORMS_PASSES_H

#include "mlir/Pass/Pass.h"

namespace mlir {
namespace lf {

//===----------------------------------------------------------------------===//
// Pass declarations
//===----------------------------------------------------------------------===//

std::unique_ptr<Pass> createDumpReactorsPass();

//===----------------------------------------------------------------------===//
// Pass registration
//===----------------------------------------------------------------------===//

#define GEN_PASS_REGISTRATION
#include "Dialect/lf/Transforms/Passes.h.inc"

} // namespace lf
} // namespace mlir

#endif // LF_TRANSFORMS_PASSES_H