/// Declaration of the rflow dialect transformation passes.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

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
