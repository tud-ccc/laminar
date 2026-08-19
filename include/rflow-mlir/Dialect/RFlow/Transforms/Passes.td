//===- Passes.td - rflow dialect pass definitions ---------*- tablegen -*-===//
//
// This is the definitions file for the rflow dialect transformation passes.
//
//===----------------------------------------------------------------------===//

#ifndef RFLOW_PASSES_TD
#define RFLOW_PASSES_TD

include "mlir/Pass/PassBase.td"

//===----------------------------------------------------------------------===//
// RFlowToQSRIRPass
//===----------------------------------------------------------------------===//

def RFlowToQSRIRPass : Pass<"rflow-to-qsrir"> {
    let summary = "Convert RFlow dialect to QSRIR dialect";

    let description = [{
        Converts RFlow operations to equivalent QSRIR operations for
        quasi-static scheduling analysis.
    }];

    let constructor = "mlir::rflow::createRFlowToQSRIRPass()";

    let dependentDialects = [
        "mlir::LLVM::LLVMDialect",
        "mlir::func::FuncDialect",
        "mlir::scf::SCFDialect",
        "mlir::qsrir::QSRIRDialect"
    ];
}


#endif // RFLOW_PASSES_TD
