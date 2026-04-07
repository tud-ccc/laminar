/// Declaration of the dump-reactors translation function.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#pragma once
#include "mlir/IR/Operation.h"
#include "llvm/Support/raw_ostream.h"

namespace mlir {
namespace rflow {
mlir::LogicalResult dumpReactors(mlir::Operation *op,
                                 llvm::raw_ostream &output);
void registerDumpReactorsTranslation();
} // namespace rflow
} // namespace mlir