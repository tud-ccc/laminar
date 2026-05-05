/// Registers the emit-reactor-uc translation.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)
#include "rflow-mlir/Target/ReactorUC/ReactorUC.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowBase.h"
#include "mlir/Tools/mlir-translate/Translation.h"
#include "mlir/Dialect/Arith/IR/Arith.h"
#include "mlir/Dialect/SCF/IR/SCF.h"

namespace mlir {
namespace rflow {

void registerEmitReactorUCTranslation()
{
    TranslateFromMLIRRegistration registration(
        "emit-reactor-uc",
        "Emit reactor-uc C code from rflow IR",
        [](mlir::Operation* op, llvm::raw_ostream &output) {
            return emitReactorUC(op, output);
        },
        [](mlir::DialectRegistry &registry) {
            registry.insert<RFlowDialect>();
            registry.insert<mlir::arith::ArithDialect>();
            registry.insert<mlir::scf::SCFDialect>();
        });
}

} // namespace rflow
} // namespace mlir
