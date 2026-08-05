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

/// @brief Creates a pass that converts QSRIR dialect to C Lang.
/// @return A unique pointer to the created pass.
std::unique_ptr<Pass> createQSRIRToCPass();

} // namespace rflow
} // namespace mlir
