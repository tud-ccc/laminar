/// Registers the dump-reactors translation with the mlir-translate tool.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)
#include "reactorflow-mlir/Dialect/rflow/IR/Ops.h"
#include "reactorflow-mlir/Dialect/rflow/IR/Dialect.h"
#include "reactorflow-mlir/Target/DumpReactors/DumpReactors.h"
#include "mlir/Tools/mlir-translate/Translation.h"

using namespace mlir;

namespace mlir {
namespace rflow {

void registerDumpReactorsTranslation()
{
    TranslateFromMLIRRegistration reg(
        "dump-reactors",
        "dump human-readable reactor information",
        [](Operation *op, raw_ostream &output) {
            return rflow::dumpReactors(op, output);
        },
        [](DialectRegistry &registry) {
            registry.insert<rflow::RflowDialect>();
        });
}

} // namespace rflow
} // namespace mlir