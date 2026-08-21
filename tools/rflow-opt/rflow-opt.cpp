/// Entry point for the rflow-opt driver.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#include "mlir/Dialect/SCF/IR/SCF.h"
#include "mlir/IR/MLIRContext.h"
#include "mlir/InitAllDialects.h"
#include "mlir/InitAllPasses.h"
#include "mlir/Pass/PassManager.h"
#include "mlir/Transforms/Passes.h"
#include "mlir/Tools/mlir-opt/MlirOptMain.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowBase.h"
#include "rflow-mlir/Dialect/QSRIR/IR/QSRIRBase.h"
#include "rflow-mlir/Dialect/QSRIR/Transforms/Passes.h"
#include "rflow-mlir/Dialect/RFlow/Transforms/Passes.h"

namespace mlir {
namespace rflow {
#define GEN_PASS_REGISTRATION
#include "rflow-mlir/Dialect/RFlow/Transforms/Passes.h.inc"
} // namespace rflow

namespace qsrir {
#define GEN_PASS_REGISTRATION
#include "rflow-mlir/Dialect/QSRIR/Transforms/Passes.h.inc"
} // namespace qsrir
} // namespace mlir

using namespace mlir;

int main(int argc, char* argv[]) {
  DialectRegistry registry;

  registerAllDialects(registry);
  registerAllPasses();

  // Register rflow-specific passes so they are available on the command line,
  // e.g. --rflow-dump-reactors, --rflow-reactor-graph, --rflow-dce.
  rflow::registerRFlowPasses();
  qsrir::registerQSRIRPasses();

  PassPipelineRegistration<>("rflow-to-qsrir-optimized",
      "Convert RFlow to QSRIR then run QSRIR optimizations",
      [](OpPassManager& pm) {
        pm.addPass(rflow::createRFlowToQSRIRPass());
        pm.addPass(qsrir::createNoAwaitAfterSignal());
        pm.addPass(qsrir::createRedundantSignals());
        pm.addPass(qsrir::createSignalBeforeAwait());
        pm.addPass(mlir::createCSEPass());
        pm.addPass(qsrir::createDeadContainers());
        pm.addPass(mlir::createSymbolDCEPass());
        pm.addPass(qsrir::createDeadSyncPoints());
      });

  PassPipelineRegistration<>("qsrir-to-standard",
      "Lower QSRIR ops to memref/arith/func/cf dialects",
      [](OpPassManager& pm) {
        pm.addPass(qsrir::createLowerQSRIRPass());
        // Follow with --convert-scf-to-cf to finish lowering scf.while ops.
      });

  registry.insert<rflow::RFlowDialect>();
  registry.insert<qsrir::QSRIRDialect>();
  registry.insert<mlir::scf::SCFDialect>();

  return asMainReturnCode(MlirOptMain(argc, argv, "rflow-mlir optimizer driver\n", registry));
}
