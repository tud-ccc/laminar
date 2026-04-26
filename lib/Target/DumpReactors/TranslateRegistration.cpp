/// Registers the dump-reactors translation with the mlir-translate tool.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#include "mlir/Dialect/Arith/IR/Arith.h"
#include "mlir/Tools/mlir-translate/Translation.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowBase.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Target/DumpReactors/DumpReactors.h"

using namespace mlir;

namespace mlir {
namespace rflow {

void registerDumpReactorsTranslation()
{
    TranslateFromMLIRRegistration reg(
        "dump-reactors",
        "dump human-readable reactor information",
        [](Operation* op, raw_ostream &output) {
            return rflow::dumpReactors(op, output);
        },
        [](DialectRegistry &registry) {
            registry.insert<rflow::RFlowDialect,
                    mlir::arith::ArithDialect>();
        });
}

} // namespace rflow
} // namespace mlir