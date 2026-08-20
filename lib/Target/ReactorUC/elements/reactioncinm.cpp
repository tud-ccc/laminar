#include "mlir/IR/BuiltinOps.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Target/ReactorUC/elements/deployment.hpp"
#include "mlir/Support/FileUtilities.h"
#include "llvm/Support/ToolOutputFile.h"
#include "llvm/Support/SourceMgr.h"
#include "mlir/Parser/Parser.h"
#include "mlir/Pass/PassManager.h"
#include "mlir/Tools/mlir-translate/Translation.h"
#include "mlir/IR/MLIRContext.h"
#include "llvm/Support/CommandLine.h"
#include "mlir/Pass/PassRegistry.h"

#include "llvm/Support/raw_ostream.h"

#include "cinm-mlir/Conversion/AlpinePasses.h"
#include "cinm-mlir/Conversion/CimPasses.h"
#include "cinm-mlir/Conversion/CinmPasses.h"
#include "cinm-mlir/Conversion/CnmPasses.h"
#include "cinm-mlir/Conversion/MemristorPasses.h"
#include "cinm-mlir/Conversion/UPMEMPasses.h"
#include "cinm-mlir/Conversion/UPMEMToLLVM/UPMEMToLLVM.h"
#include "cinm-mlir/Dialect/Alpine/IR/AlpineDialect.h"
#include "cinm-mlir/Dialect/Alpine/Transforms/Passes.h"
#include "cinm-mlir/Dialect/Cim/IR/CimDialect.h"
#include "cinm-mlir/Dialect/Cim/Transforms/Passes.h"
#include "cinm-mlir/Dialect/Cinm/IR/CinmDialect.h"
#include "cinm-mlir/Dialect/Cinm/Transforms/Passes.h"
#include "cinm-mlir/Dialect/Cnm/IR/CnmDialect.h"
#include "cinm-mlir/Dialect/Cnm/Transforms/Passes.h"
#include "cinm-mlir/Dialect/Memristor/IR/MemristorDialect.h"
#include "cinm-mlir/Dialect/Memristor/Transforms/Passes.h"
#include "cinm-mlir/Dialect/UPMEM/IR/UPMEMDialect.h"
#include "cinm-mlir/Dialect/UPMEM/Transforms/Passes.h"

#ifdef CINM_TORCH_MLIR_ENABLED
#include "cinm-mlir/Conversion/CinmFrontendPasses.h" // Does the TorchToCinm pass
#include "torch-mlir/Conversion/Passes.h"
#include "torch-mlir/Dialect/Torch/IR/TorchDialect.h"
#include "torch-mlir/Dialect/Torch/Transforms/Passes.h"
#include "torch-mlir/Dialect/TorchConversion/IR/TorchConversionDialect.h"
#include "torch-mlir/Dialect/TorchConversion/Transforms/Passes.h"
#include "torch-mlir/RefBackend/Passes.h"
#endif

#include <mlir/IR/DialectRegistry.h>
#include <mlir/Dialect/Bufferization/Transforms/Passes.h>
#include <mlir/InitAllExtensions.h>

#include "mlir/IR/MLIRContext.h"
#include "mlir/InitAllDialects.h"
#include "mlir/InitAllPasses.h"
#include "mlir/Support/FileUtilities.h"
#include "mlir/Tools/mlir-opt/MlirOptMain.h"

static constexpr const char* kCimOptPipeline = R"PIPELINE(
func.func(convert-linalg-to-cinm),
cinm-annotate-tiles{ops=gemv tile-sizes=32x32},
cinm-annotate-tiles{ops=gemv tile-sizes=32x32},
cinm-annotate-tiles{ops=gemm tile-sizes=32x32x32},
cinm-annotate-tiles{ops=batch_gemv tile-sizes=32x32x32},
cinm-annotate-tiles{ops=batch_gemm tile-sizes=32x32x32x32},
cinm-annotate-tiles{ops=activate tile-sizes=32},
cinm-gemm-to-gemv{split-dim=2},
cinm-tiling,
lower-affine,
scf-for-loop-canonicalization,
func.func(cinm-gemv-min-write),
func.func(cinm-decompose-accum),
func.func(cinm-insert-quantization{ops=gemm,gemv qtype=i8 scale=0.03125 zp=0 rounding=nearest narrow-range=false}),
lower-affine,
func.func(cinm-relower),
func.func(linalg-generalize-named-ops,canonicalize,scf-for-loop-canonicalization),
one-shot-bufferize{bufferize-function-boundaries},
cinm-memory-cleanup,
func.func(convert-cinm-to-cim,cim-mark-relower{ops=add,relu}),
func.func(convert-cim-to-alpine,cim-cleanup-unsupported),
func.func(alpine-hoist-write-weights),
convert-alpine-to-func,
convert-linalg-to-loops,
lower-affine,
convert-scf-to-cf,
canonicalize,
resolve-ranked-shaped-type-result-dims,
expand-strided-metadata,
memref-expand,
canonicalize,
lower-affine,
canonicalize,
convert-vector-to-llvm,
convert-math-to-llvm,
convert-arith-to-llvm,
convert-index-to-llvm,
convert-scf-to-cf,
convert-cf-to-llvm,
convert-func-to-llvm,
finalize-memref-to-llvm,
canonicalize,
convert-to-llvm,
reconcile-unrealized-casts,
canonicalize
)PIPELINE";

using namespace mlir;

LogicalResult runCinmPipelineOnFile(std::string filename, std::string outpath) {
  DialectRegistry registry;
  registry.insert<rflow::RFlowDialect>();
  registerAllDialects(registry);

  registry.insert<cinm::CinmDialect,           //
                  cim::CimDialect,             //
                  cnm::CnmDialect,             //
                  memristor::MemristorDialect, //
                  alpine::AlpineDialect,       //
                  upmem::UPMEMDialect>();
#ifdef CINM_TORCH_MLIR_ENABLED
  registry.insert<torch::Torch::TorchDialect>();
  registry.insert<torch::TorchConversion::TorchConversionDialect>();

  torch::registerTorchConversionPasses();
  torch::registerConversionPasses();
  torch::registerTorchPasses();
  torch::RefBackend::registerRefBackendPasses();
#endif

  registerAllPasses();
  registerAllExtensions(registry);
#ifdef CINM_TORCH_MLIR_ENABLED
  registerCinmFrontendConversionPasses();
#endif
  registerAlpineConversionPasses();
  registerCinmConversionPasses();
  registerCimConversionPasses();
  registerCnmConversionPasses();
  registerMemristorConversionPasses();
  cinm::registerCinmBufferizableOpInterfaces(registry);
  cim::registerCimTransformsPasses();
  cnm::registerCnmBufferizationExternalModels(registry);
  cnm::registerCnmTransformsPasses();
  cinm::registerCinmTransformsPasses();
  memristor::registerMemristorTransformsPasses();

  alpine::registerAlpineTransformsPasses();
  alpine::registerAlpineConversionPasses();
  upmem::registerConvertUpmemToLLvmInterface(registry);

  registerUPMEMTransformsPasses();
  registerUPMEMConversionPasses();

  bufferization::registerBufferizationPasses();

  mlir::MLIRContext ctx(registry);

  std::string errorMessage;
  auto file = openInputFile(filename, &errorMessage);
  if (!file) {
    llvm::errs() << "cinm-input: " << errorMessage << "\n";
    return failure();
  }

  llvm::SourceMgr sourceMgr;
  sourceMgr.AddNewSourceBuffer(std::move(file), llvm::SMLoc());

  OwningOpRef<Operation*> modulei = parseSourceFile<ModuleOp>(sourceMgr, &ctx);
  if (!modulei) {
    llvm::errs() << "cinm-input: failed to parse " << "\n";
    return failure();
  }

  PassManager pm(&ctx);
  if (failed(parsePassPipeline(kCimOptPipeline, pm))) {
    llvm::errs() << "cinm-input: failed to parse cim-opt pipeline string\n";
    return failure();
  }
  if (failed(pm.run(*modulei))) {
    llvm::errs() << "cinm-input: cim-opt pipeline failed on " << "\n";
    return failure();
  }

  std::string outPath = outpath + "/gemm_output.mlir";

  std::string outErr;
  auto outFile = openOutputFile(outPath, &outErr);
  if (!outFile) {
    llvm::errs() << "cinm-output: " << outErr << "\n";
    return failure();
  }

  (*modulei)->print(outFile->os());
  outFile->keep();
  llvm::errs() << "cim-opt pipeline result written to " << outPath << "\n";

  return success();
}
