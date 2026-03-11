#ifndef RFLOW_PASSES_TD
#define RFLOW_PASSES_TD

include "mlir/Pass/PassBase.td"

//===----------------------------------------------------------------------===//
// RflowDumpReactorsPass
//===----------------------------------------------------------------------===//

def RflowDumpReactorsPass : Pass<"rflow-dump-reactors"> {
    let summary = "Dump information about all reactors";
    
    let description = [{
        This pass traverses the IR and prints information about all reactors,
        including their ports, state variables, timers, and reactions.
    }];
    
    let constructor = "mlir::rflow::createDumpReactorsPass()";
}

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

//===----------------------------------------------------------------------===//
// RflowDeadCodeEliminationPass
//===----------------------------------------------------------------------===//

def RflowDeadCodeEliminationPass : Pass<"rflow-dce"> {
    let summary = "Remove unused reactors, states, and actions";
    
    let description = [{
        This pass removes dead code from LF programs:
        1. StateOp: removed if not referenced by any reaction (load/store)
        2. ActionOp: removed if not referenced by any reaction (trigger/schedule)
        3. ReactorOp: removed if not instantiated by any other reactor
        
        The main/top-level reactor (with no inputs/outputs) is preserved.
    }];
    
    let constructor = "mlir::rflow::createDeadCodeEliminationPass()";
}

#endif // RFLOW_PASSES_TD
