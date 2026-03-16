#include "reactorflow-mlir/InitAllTranslations.h"
#include "mlir/InitAllTranslations.h"
#include "mlir/Tools/mlir-translate/MlirTranslateMain.h"

using namespace mlir;

int main(int argc, char *argv[])
{
    registerAllTranslations();
    registerAllRflowTranslations();
    return failed(
        mlirTranslateMain(argc, argv, "Rflow Translation Tool"));
}