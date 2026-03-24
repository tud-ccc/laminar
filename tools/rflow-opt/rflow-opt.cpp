/// Entry point for the rflow-opt driver.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#include "mlir/IR/MLIRContext.h"
#include "mlir/InitAllDialects.h"
#include "mlir/InitAllPasses.h"
#include "mlir/Tools/mlir-opt/MlirOptMain.h"
#include "reactorflow-mlir/Dialect/rflow/IR/Dialect.h"
#include "reactorflow-mlir/Dialect/rflow/Transforms/Passes.h"

// Expand the generated per-pass registration functions inside the rflow
// namespace so that registerMLIRRflowPasses() is callable as rflow::...
namespace mlir {
namespace rflow {
#define GEN_PASS_REGISTRATION
#include "reactorflow-mlir/Dialect/rflow/Transforms/Passes.h.inc"
} // namespace rflow
} // namespace mlir

using namespace mlir;

int main(int argc, char* argv[])
{
    DialectRegistry registry;

    registerAllDialects(registry);
    registerAllPasses();

    // Register rflow-specific passes so they are available on the command line,
    // e.g. --rflow-dump-reactors, --rflow-reactor-graph, --rflow-dce.
    rflow::registerMLIRRflowPasses();

    registry.insert<rflow::RflowDialect>();

    return asMainReturnCode(MlirOptMain(
        argc,
        argv,
        "reactorflow-mlir optimizer driver\n",
        registry));
}