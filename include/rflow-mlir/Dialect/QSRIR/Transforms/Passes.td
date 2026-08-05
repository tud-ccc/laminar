//===- Passes.td - qsrir dialect pass definitions ---------*- tablegen -*-===//
//
// This is the definitions file for the qsrir dialect transformation passes.
//
//===----------------------------------------------------------------------===//

#ifndef QSRIR_PASSES_TD
#define QSRIR_PASSES_TD

include "mlir/Pass/PassBase.td"

//===----------------------------------------------------------------------===//
// RFlowToQSRIRPass
//===----------------------------------------------------------------------===//

def QSRIRToCPass : Pass<"qsrir-to-c"> {
    let summary = "Convert QSRIR dialect back to C";

    let description = [{
        Converts RFlow operations to equivalent QSRIR operations for
        quasi-static scheduling analysis.
    }];

    let constructor = "mlir::rflow::createQSRIRToCPass()";

    let dependentDialects = [
        "mlir::LLVM::LLVMDialect",
        "mlir::func::FuncDialect",
        "mlir::qsrir::QSRIRDialect"
    ];
}


#endif // QSRIR_PASSES_TD
