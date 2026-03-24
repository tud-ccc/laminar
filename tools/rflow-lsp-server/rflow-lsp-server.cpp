/// Entry point for the rflow LSP language server.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#include "mlir/IR/MLIRContext.h"
#include "mlir/InitAllDialects.h"
#include "mlir/Tools/mlir-lsp-server/MlirLspServerMain.h"
#include "reactorflow-mlir/Dialect/rflow/IR/Dialect.h"

using namespace mlir;

int main(int argc, char* argv[])
{
    DialectRegistry registry;
    registerAllDialects(registry);

    registry.insert<rflow::RflowDialect>();

    // return asMainReturnCode(MlirLspServerMain(argc, argv, registry));
    return failed(MlirLspServerMain(argc, argv, registry));
}
