/// Entry point for the rflow-opt driver.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#include "mlir/Dialect/SCF/IR/SCF.h"
#include "mlir/IR/MLIRContext.h"
#include "mlir/InitAllDialects.h"
#include "mlir/InitAllPasses.h"
#include "mlir/Tools/mlir-opt/MlirOptMain.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowBase.h"
#include "rflow-mlir/Dialect/QSRIR/IR/QSRIRBase.h"
#include "rflow-mlir/Dialect/RFlow/Transforms/Passes.h"

// Expand the generated per-pass registration functions inside the rflow
// namespace so that registerMLIRRFlowPasses() is callable as rflow::...
namespace mlir {
namespace rflow {
#define GEN_PASS_REGISTRATION
#include "rflow-mlir/Dialect/RFlow/Transforms/Passes.h.inc"
} // namespace rflow
} // namespace mlir

using namespace mlir;

int main(int argc, char* argv[]) {
  DialectRegistry registry;

  registerAllDialects(registry);
  registerAllPasses();

  // Register rflow-specific passes so they are available on the command line,
  // e.g. --rflow-dump-reactors, --rflow-reactor-graph, --rflow-dce.
  rflow::registerRFlowPasses();

  registry.insert<rflow::RFlowDialect>();
  registry.insert<qsrir::QSRIRDialect>();
  registry.insert<mlir::scf::SCFDialect>();

  return asMainReturnCode(MlirOptMain(argc, argv, "rflow-mlir optimizer driver\n", registry));
}