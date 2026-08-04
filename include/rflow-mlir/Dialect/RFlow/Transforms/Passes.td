//===- Passes.td - rflow dialect pass definitions ---------*- tablegen -*-===//
//
// This is the definitions file for the rflow dialect transformation passes.
//
//===----------------------------------------------------------------------===//

#ifndef RFLOW_PASSES_TD
#define RFLOW_PASSES_TD

include "mlir/Pass/PassBase.td"

//===----------------------------------------------------------------------===//
// RFlowReactorGraphPass
//===----------------------------------------------------------------------===//

def RFlowReactorGraphPass : Pass<"rflow-reactor-graph"> {
    let summary = "Print reactor instance topology graph";
    
    let description = [{
        This pass analyzes the reactor hierarchy and prints a topology graph
        showing how reactor instances are connected via ports. The output
        uses a text-based format that visualizes the connection relationships
        between reactor instances.
        
        Example output:
        ```
        === Reactor Graph: @Main ===
        Instances:
          @s : @Sender
          @r : @Receiver
        Connections:
          @s::@out --> @r::@in
        ===========================
        ```
    }];
    
    let constructor = "mlir::rflow::createReactorGraphPass()";
}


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
        "mlir::qsrir::QSRIRDialect"
    ];
}


#endif // RFLOW_PASSES_TD
