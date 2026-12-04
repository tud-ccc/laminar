/// Declaration of the qsrir dialect transformation passes.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#ifndef QSRIR_PASSES_HPP
#define QSRIR_PASSES_HPP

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
std::unique_ptr<Pass> createStoreBeforeLoad();
std::unique_ptr<Pass> createQSRIRToMLIRPass();

std::unique_ptr<Pass> createInjectReactionBodiesPass();
std::unique_ptr<Pass> createVerifySyncPoints();

// Suffix appended to every backward (loop-carried) periodic sync point symbol.
// The VerifySyncPoints pass uses this to allow the expected +1 signal surplus
// from the init-phase seed. Keep in sync with the emitter in qsrir.cpp.
inline constexpr std::string_view kBackwardSyncSuffix = "_back";

struct InjectReactionBodiesOptions {
  std::string file;
};

std::unique_ptr<Pass> createInjectReactionBodiesPass(InjectReactionBodiesOptions options);

} // namespace qsrir
} // namespace mlir

#endif //QSRIR_PASSES_HPP
