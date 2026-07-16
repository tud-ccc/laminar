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

/// @brief Creates a pass that dumps reactor information to stdout.
/// @return A unique pointer to the created pass.
std::unique_ptr<Pass> createDumpReactorsPass();

/// @brief Creates a pass that prints the reactor connection graph.
/// @return A unique pointer to the created pass.
std::unique_ptr<Pass> createReactorGraphPass();

/// @brief Creates a pass that converts RFlow dialect to QSRIR dialect.
/// @return A unique pointer to the created pass.
std::unique_ptr<Pass> createRFlowToQSRIRPass();

} // namespace rflow
} // namespace mlir
