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
#include "laminar/Dialect/RFlow/IR/RFlowBase.h"
#include "laminar/Dialect/QSRIR/IR/QSRIRBase.h"
#include "laminar/Dialect/RHPAL/IR/RHPALBase.h"
#include "laminar/Dialect/QSRIR/Transforms/Passes.h"
#include "laminar/Dialect/RFlow/Transforms/Passes.h"
#include "mlir/Conversion/Passes.h"
#include "mlir/Pass/PassManager.h"
#include "mlir/Pass/PassRegistry.h"
#include "mlir/Conversion/SCFToControlFlow/SCFToControlFlow.h"
#include "mlir/Dialect/SCF/IR/SCF.h"
#include "mlir/Dialect/ControlFlow/IR/ControlFlow.h"

namespace mlir {
namespace rflow {
#define GEN_PASS_REGISTRATION
#include "laminar/Dialect/RFlow/Transforms/Passes.h.inc"
} // namespace rflow

namespace qsrir {
#define GEN_PASS_REGISTRATION
#include "laminar/Dialect/QSRIR/Transforms/Passes.h.inc"
} // namespace qsrir
} // namespace mlir

using namespace mlir;

struct RFlowToQSRIROptimizedOptions
    : public PassPipelineOptions<RFlowToQSRIROptimizedOptions> {
  Option<std::size_t> cores{*this, "cores",
      llvm::cl::desc("Number of cores to target when assigning reactions to the static schedule"),
      llvm::cl::init(1)};
};

int main(int argc, char* argv[]) {
  DialectRegistry registry;

  registerAllDialects(registry);
  registerAllPasses();

  // Register rflow-specific passes so they are available on the command line,
  // e.g. --rflow-dump-reactors, --rflow-reactor-graph, --rflow-dce.
  rflow::registerRFlowPasses();
  qsrir::registerQSRIRPasses();

  PassPipelineRegistration<RFlowToQSRIROptimizedOptions>(
      "rflow-to-qsrir-optimized",
      "Convert RFlow to QSRIR then run QSRIR optimizations",
      [](OpPassManager& pm, const RFlowToQSRIROptimizedOptions& opts) {
        rflow::RFlowToQSRIRPassOptions pass_opts;
        pass_opts.cores = opts.cores;
        pm.addPass(rflow::createRFlowToQSRIRPass(pass_opts));
        //pm.addPass(qsrir::createNoAwaitAfterSignal());
        //pm.addPass(qsrir::createRedundantSignals());
        //pm.addPass(qsrir::createSignalBeforeAwait());
        pm.addPass(mlir::createCSEPass());
        pm.addPass(mlir::createSymbolDCEPass());
        pm.addPass(mlir::createCSEPass());
        pm.addPass(mlir::createCanonicalizerPass());
        pm.addPass(mlir::createSCCPPass());
        pm.addPass(mlir::createSymbolDCEPass());
        pm.addPass(mlir::createRemoveDeadValuesPass());
        pm.addPass(mlir::createCanonicalizerPass());
        //pm.addPass(qsrir::createSignalBeforeAwait());
        pm.addPass(mlir::createSymbolDCEPass());
        pm.addPass(qsrir::createVerifySyncPoints());
      });

  PassPipelineRegistration<>("qsrir-to-mlir",
      "Lower QSRIR ops to memref/arith/func/cf dialects",
      [](OpPassManager& pm) {
        pm.addPass(qsrir::createQSRIRToMLIRPass());
        pm.addPass(mlir::createCanonicalizerPass());
        pm.addPass(mlir::createCSEPass());
        pm.addPass(mlir::createSymbolDCEPass());
        pm.addPass(mlir::createCanonicalizerPass());
      });


  PassPipelineRegistration<>("mlir-to-llvm",
      "Lowers the generated MLIR to LLVM, performs scf->cf, arith->llvm, func->llvm",
      [](OpPassManager& pm) {
        // Stage 1: High-Level Optimizations
        pm.addPass(mlir::createCanonicalizerPass()); // Constant folding & dead code elimination
        pm.addPass(mlir::createCSEPass());           // Common Subexpression Elimination

        // Stage 2: Progressive Lowering
        pm.addPass(mlir::createSCFToControlFlowPass());

        // Stage 3: Target Conversion to LLVM Dialect
        pm.addPass(mlir::createArithToLLVMConversionPass());
        pm.addPass(mlir::createFinalizeMemRefToLLVMConversionPass());
        pm.addPass(mlir::createConvertIndexToLLVMPass());
        pm.addPass(mlir::createConvertControlFlowToLLVMPass());
        pm.addPass(mlir::createConvertFuncToLLVMPass());

        // Stage 4: Post-lowering Cleanups
        pm.addPass(mlir::createCanonicalizerPass());
        pm.addPass(mlir::createCSEPass());
        pm.addPass(mlir::createReconcileUnrealizedCastsPass());
      });

  registry.insert<rflow::RFlowDialect>();
  registry.insert<qsrir::QSRIRDialect>();
  registry.insert<rhpal::RHPALDialect>();
  registry.insert<mlir::scf::SCFDialect>();

  return asMainReturnCode(MlirOptMain(argc, argv, "rflow-mlir optimizer driver\n", registry));
}
