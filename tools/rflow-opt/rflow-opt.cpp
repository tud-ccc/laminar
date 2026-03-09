#include "mlir/IR/MLIRContext.h"
#include "mlir/InitAllDialects.h"
#include "mlir/InitAllPasses.h"
#include "mlir/Tools/mlir-opt/MlirOptMain.h"
#include "reactorflow-mlir/Dialect/rflow/IR/Dialect.h"

using namespace mlir;

int main(int argc, char* argv[])
{
    DialectRegistry registry;

    registerAllDialects(registry);
    registerAllPasses();

    registry.insert<rflow::RflowDialect>();

    return asMainReturnCode(MlirOptMain(
        argc,
        argv,
        "reactorflow-mlir optimizer driver\n",
        registry));
}
