/// Entry point for the rflow-translate driver.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#include "mlir/InitAllTranslations.h"
#include "mlir/Tools/mlir-translate/MlirTranslateMain.h"
#include "rflow-mlir/InitAllTranslations.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowBase.h"
#include "mlir/IR/DialectRegistry.h"


using namespace mlir;

int main(int argc, char* argv[])
{
    registerAllTranslations();
    registerAllRFlowTranslations();
    DialectRegistry registry;
    registry.insert<rflow::RFlowDialect>();
    return failed(mlirTranslateMain(argc, argv, "RFlow Translation Tool"));
}