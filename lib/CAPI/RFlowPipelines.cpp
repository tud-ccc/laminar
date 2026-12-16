#include "laminar/CAPI/RFlowPipelines.h"

#include "mlir/CAPI/IR.h"   // unwrap(MlirModule) → mlir::ModuleOp, etc.
#include "mlir-c/Support.h" // mlirLogicalResultSuccess/Failure

#include "mlir/Conversion/Passes.h"
#include "mlir/Dialect/ControlFlow/IR/ControlFlow.h"
#include "mlir/Dialect/SCF/IR/SCF.h"
#include "mlir/InitAllDialects.h"
#include "mlir/InitAllPasses.h"
#include "mlir/Pass/PassManager.h"
#include "mlir/Transforms/Passes.h"
#include "laminar/Dialect/QSRIR/IR/QSRIRBase.h"
#include "laminar/Dialect/QSRIR/Transforms/Passes.h"
#include "laminar/Dialect/RFlow/IR/RFlowBase.h"
#include "laminar/Dialect/RFlow/Transforms/Passes.h"
#include "laminar/Target/RFlowToReactorUC/ReactorUC.h"

#include "mlir/Target/LLVMIR/Dialect/All.h"
#include "mlir/Target/LLVMIR/Export.h"

#include "llvm/IR/LegacyPassManager.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/TargetSelect.h"
#include "llvm/Support/raw_ostream.h"
#include "llvm/Target/TargetMachine.h"
#include "llvm/Target/TargetOptions.h"
#include "llvm/TargetParser/Host.h"
#include <cstdlib>
#include <cstring>

// Forward-declare the internal translation function; defined in
// lib/Target/RFlowToReactionBodies/RFlowToReactionBodies.cpp.
namespace mlir::rflow {
mlir::LogicalResult emitReactionBodies(mlir::Operation* op, llvm::raw_ostream& output);
} // namespace mlir::rflow

static MlirLogicalResult toC(mlir::LogicalResult r) {
  return mlir::succeeded(r) ? mlirLogicalResultSuccess() : mlirLogicalResultFailure();
}

// ---------------------------------------------------------------------------

void registerDialects(MlirContext ctx) {
  mlir::MLIRContext* context = unwrap(ctx);
  mlir::DialectRegistry registry;
  mlir::registerAllDialects(registry);
  mlir::registerAllPasses();
  registry.insert<mlir::rflow::RFlowDialect, mlir::qsrir::QSRIRDialect, mlir::scf::SCFDialect,
                  mlir::cf::ControlFlowDialect>();
  context->appendDialectRegistry(registry);
  context->loadAllAvailableDialects();
}

MlirLogicalResult runRFlowToQSRIR(MlirModule module, size_t cores, const char* scheduler,
                                  const char* external_scheduler) {
  auto module_op = unwrap(module);
  mlir::PassManager pm(module_op.getContext());

  mlir::rflow::RFlowToQSRIRPassOptions pass_opts;
  pass_opts.cores = cores;
  pass_opts.scheduler = scheduler ? scheduler : "greedy";
  pass_opts.external_scheduler = external_scheduler ? external_scheduler : "";
  pm.addPass(mlir::rflow::createRFlowToQSRIRPass(pass_opts));
  pm.addPass(mlir::createCSEPass());
  pm.addPass(mlir::createSymbolDCEPass());
  pm.addPass(mlir::createCSEPass());
  pm.addPass(mlir::createCanonicalizerPass());
  pm.addPass(mlir::createSCCPPass());
  pm.addPass(mlir::createSymbolDCEPass());
  pm.addPass(mlir::createRemoveDeadValuesPass());
  pm.addPass(mlir::createCanonicalizerPass());
  pm.addPass(mlir::createSymbolDCEPass());
  pm.addPass(mlir::qsrir::createVerifySyncPoints());

  return toC(pm.run(module_op));
}

MlirLogicalResult runQSRIRToMLIR(MlirModule module) {
  auto module_op = unwrap(module);
  mlir::PassManager pm(module_op.getContext());

  pm.addPass(mlir::qsrir::createQSRIRToMLIRPass());
  pm.addPass(mlir::createCanonicalizerPass());
  pm.addPass(mlir::createCSEPass());
  pm.addPass(mlir::createSymbolDCEPass());
  pm.addPass(mlir::createCanonicalizerPass());

  return toC(pm.run(module_op));
}

MlirLogicalResult runMLIRToLLVM(MlirModule module) {
  auto module_op = unwrap(module);
  mlir::PassManager pm(module_op.getContext());

  pm.addPass(mlir::createCanonicalizerPass());
  pm.addPass(mlir::createCSEPass());
  pm.addPass(mlir::createSCFToControlFlowPass());
  pm.addPass(mlir::createArithToLLVMConversionPass());
  pm.addPass(mlir::createFinalizeMemRefToLLVMConversionPass());
  pm.addPass(mlir::createConvertIndexToLLVMPass());
  pm.addPass(mlir::createConvertControlFlowToLLVMPass());
  pm.addPass(mlir::createConvertFuncToLLVMPass());
  pm.addPass(mlir::createCanonicalizerPass());
  pm.addPass(mlir::createCSEPass());
  pm.addPass(mlir::createReconcileUnrealizedCastsPass());

  return toC(pm.run(module_op));
}

MlirLogicalResult injectReactionBodies(MlirModule module, const char* bodies_ll_path) {
  auto module_op = unwrap(module);
  mlir::PassManager pm(module_op.getContext());

  mlir::qsrir::InjectReactionBodiesOptions opts;
  opts.file = bodies_ll_path;
  pm.addPass(mlir::qsrir::createInjectReactionBodiesPass(std::move(opts)));

  return toC(pm.run(module_op));
}

char* emitReactionBodies(MlirModule module) {
  auto module_op = unwrap(module);

  std::string buf;
  llvm::raw_string_ostream os(buf);
  if (failed(mlir::rflow::emitReactionBodies(module_op.getOperation(), os)))
    return nullptr;

  char* result = static_cast<char*>(std::malloc(buf.size() + 1));
  if (!result)
    return nullptr;
  std::memcpy(result, buf.data(), buf.size() + 1);
  return result;
}

MlirLogicalResult emitReactorUC(MlirModule module) {
  auto module_op = unwrap(module);
  // The code goes to files; the stream only gets a header comment.
  return toC(mlir::rflow::emitRFlowToReactorUC(module_op.getOperation(), llvm::nulls()));
}

void freeString(char* s) { std::free(s); }

MlirLogicalResult emitToObjectFile(MlirModule module, const char* output_path) {
  mlir::ModuleOp mod = unwrap(module);

  llvm::InitializeNativeTarget();
  llvm::InitializeNativeTargetAsmPrinter();

  // Register the LLVMIR translation interfaces for all dialects present in the
  // module (builtin.module, llvm.func, etc.) so translateModuleToLLVMIR can
  // walk them.
  mlir::DialectRegistry translationRegistry;
  mlir::registerAllToLLVMIRTranslations(translationRegistry);
  mod.getContext()->appendDialectRegistry(translationRegistry);

  llvm::LLVMContext llvmCtx;
  std::unique_ptr<llvm::Module> llvmMod = mlir::translateModuleToLLVMIR(mod, llvmCtx);
  if (!llvmMod) {
    mod.emitError("failed to translate LLVM dialect to LLVM IR");
    return mlirLogicalResultFailure();
  }

  llvm::Triple triple(llvm::sys::getDefaultTargetTriple());
  std::string cpu = llvm::sys::getHostCPUName().str();
  llvmMod->setTargetTriple(triple);

  std::string errMsg;
  const llvm::Target* target = llvm::TargetRegistry::lookupTarget(triple, errMsg);
  if (!target) {
    mod.emitError(llvm::Twine("no target for '") + triple.str() + "': " + errMsg);
    return mlirLogicalResultFailure();
  }

  llvm::TargetOptions opts;
  auto tm = std::unique_ptr<llvm::TargetMachine>(target->createTargetMachine(
      triple, cpu, "", opts, llvm::Reloc::PIC_, std::nullopt, llvm::CodeGenOptLevel::Aggressive));
  llvmMod->setDataLayout(tm->createDataLayout());

  std::error_code ec;
  llvm::raw_fd_ostream out(output_path, ec, llvm::sys::fs::OF_None);
  if (ec) {
    mod.emitError(llvm::Twine("cannot open '") + output_path + "': " + ec.message());
    return mlirLogicalResultFailure();
  }

  llvm::legacy::PassManager codegenPM;
  if (tm->addPassesToEmitFile(codegenPM, out, nullptr, llvm::CodeGenFileType::ObjectFile)) {
    mod.emitError("target cannot emit object files");
    return mlirLogicalResultFailure();
  }
  codegenPM.run(*llvmMod);
  out.flush();

  return mlirLogicalResultSuccess();
}
