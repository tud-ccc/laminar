/// Declaration of the dump-reactors translation function.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#pragma once
#include "mlir/IR/Operation.h"

#include "llvm/Support/raw_ostream.h"

namespace mlir {
namespace rflow {
mlir::LogicalResult

/// @brief Dumps human-readable reactor information from a ModuleOp.
/// @param op The top-level operation (expected to be a ModuleOp).
/// @param output The output stream to write to.
/// @return Success if op is a ModuleOp, failure otherwise.
dumpReactors(mlir::Operation* op, llvm::raw_ostream& output);

/// @brief Registers the dump-reactors translation with mlir-translate.
void registerDumpReactorsTranslation();
} // namespace rflow
} // namespace mlir