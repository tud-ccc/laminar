#include "Dialect/lf/IR/LFAttributes.h"
#include "Dialect/lf/IR/LFDialect.h"
#include "Dialect/lf/IR/LFOps.h"
#include "Dialect/lf/IR/LFTypes.h"
#include "Dialect/lf/IR/LFEnums.h"
#include "Dialect/lf/Transforms/Passes.h" 

#include "mlir/IR/AsmState.h"
#include "mlir/IR/Dialect.h"
#include "mlir/IR/MLIRContext.h"
#include "mlir/InitAllDialects.h"
#include "mlir/Dialect/Arith/IR/Arith.h"
#include "mlir/Dialect/Func/IR/FuncOps.h" 

#include "mlir/InitAllPasses.h"
#include "mlir/Pass/Pass.h"
#include "mlir/Pass/PassManager.h"
#include "mlir/Support/FileUtilities.h"
#include "mlir/Tools/mlir-opt/MlirOptMain.h"

#include "llvm/Support/CommandLine.h"
#include "llvm/Support/InitLLVM.h"
#include "llvm/Support/SourceMgr.h"
#include "llvm/Support/ToolOutputFile.h"
#include "llvm/Support/raw_ostream.h"

using namespace mlir;
int main(int argc, char **argv) {

  lf::registerLFPasses();

  DialectRegistry registry;

  registry.insert<mlir::lf::LFDialect>();

  registry.insert<arith::ArithDialect>();
  registry.insert<func::FuncDialect>();

  return mlir::asMainReturnCode(
      mlir::MlirOptMain(argc, argv, "LF optimizer driver\n", registry));
}