/// Registers the emit-reactor-uc translation.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)
#include "mlir/Dialect/Arith/IR/Arith.h"
#include "mlir/Dialect/LLVMIR/LLVMDialect.h"
#include "mlir/Dialect/SCF/IR/SCF.h"
#include "mlir/Tools/mlir-translate/Translation.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowBase.h"
#include "rflow-mlir/Target/RFlowToReactionBodies/RFlowToReactionBodies.h"

#include <mlir/Dialect/EmitC/IR/EmitC.h>

namespace mlir {
namespace rflow {

void registerEmitReactionBodies() {
  TranslateFromMLIRRegistration registration(
      "emit-reaction-bodies", "Emit reaction bodies, that can be integrated with the ",
      [](mlir::Operation* op, llvm::raw_ostream& output) { return emitReactionBodies(op, output); },
      [](mlir::DialectRegistry& registry) {
        registry.insert<RFlowDialect>();
        registry.insert<mlir::arith::ArithDialect>();
        registry.insert<mlir::scf::SCFDialect>();
        registry.insert<mlir::emitc::EmitCDialect>();
        registry.insert<mlir::LLVM::LLVMDialect>();
      });
}

} // namespace rflow
} // namespace mlir
