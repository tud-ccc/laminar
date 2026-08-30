/// Declaration of the qsrir dialect transformation passes.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#include "mlir/Pass/Pass.h"

namespace mlir {
namespace rflow {

std::unique_ptr<Pass> createQSRIRToCPass();

} // namespace rflow

namespace qsrir {

//===----------------------------------------------------------------------===//
// Pass declarations
//===----------------------------------------------------------------------===//

std::unique_ptr<Pass> createNoAwaitAfterSignal();
std::unique_ptr<Pass> createRedundantSignals();
std::unique_ptr<Pass> createSignalBeforeAwait();
std::unique_ptr<Pass> createDeadSyncPoints();
std::unique_ptr<Pass> createStoreBeforeLoad();
std::unique_ptr<Pass> createDeadContainers();
std::unique_ptr<Pass> createLowerQSRIRPass();
std::unique_ptr<Pass> createQSRIRToReactorUCPass();

} // namespace qsrir
} // namespace mlir
