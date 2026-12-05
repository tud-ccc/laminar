/// Declaration of the reactor-uc C code generation translation.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)
#pragma once
#include "mlir/IR/Operation.h"

#include "llvm/Support/raw_ostream.h"

namespace mlir {
namespace rflow {

/// @brief Emits reactor-uc C code (header + source) from a ModuleOp.
/// @param op     The top-level operation (expected to be a ModuleOp).
/// @param output The output stream to write the generated C code to.
/// @return Success if code generation succeeded, failure otherwise.
mlir::LogicalResult emitRFlowToReactorUC(mlir::Operation* op, llvm::raw_ostream& output);

/// @brief Registers the emit-reactor-uc translation with rflow-translate.
void registerEmitRFlowToReactorUCTranslation();

} // namespace rflow
} // namespace mlir