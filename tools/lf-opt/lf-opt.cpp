#include "Dialect/lf/IR/LFDialect.h"
#include "Dialect/lf/IR/LFOps.h"

#include "mlir/IR/DialectRegistry.h"
#include "mlir/IR/MLIRContext.h"
#include "mlir/InitAllDialects.h"
#include "mlir/InitAllPasses.h"
#include "mlir/Tools/mlir-opt/MlirOptMain.h"

using namespace mlir;

int main(int argc, char **argv) {
  // 注册所有 MLIR 核心方言和 Pass
  mlir::registerAllPasses();

  mlir::DialectRegistry registry;

  // 注册 MLIR 核心方言
  mlir::registerAllDialects(registry);

  // 注册我们的 LF 方言
  registry.insert<mlir::lf::LFDialect>();

  return mlir::asMainReturnCode(
      mlir::MlirOptMain(argc, argv, "LF dialect optimizer\n", registry));
}