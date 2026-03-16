#ifndef RFLOW_PASSES_TD
#define RFLOW_PASSES_TD

include "mlir/Pass/PassBase.td"

//===----------------------------------------------------------------------===//
// RflowReactorGraphPass
//===----------------------------------------------------------------------===//

def RflowReactorGraphPass : Pass<"rflow-reactor-graph"> {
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


#endif // RFLOW_PASSES_TD
