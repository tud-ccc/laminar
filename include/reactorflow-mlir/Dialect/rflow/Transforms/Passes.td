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
// RflowConnectionTypeCheckPass
//===----------------------------------------------------------------------===//

def RflowConnectionTypeCheckPass : Pass<"rflow-connection-type-check"> {
    let summary = "Check that connection source and destination port types match";
    
    let description = [{
        This pass verifies type safety of all rflow.connection operations.
        For each connection, it resolves the actual MLIR type of the source
        port and the destination port, and reports an error if they differ.
        
        This catches type mismatches that cross reactor boundaries, e.g.:
        
        ```
        rflow.reactor @Producer() -> (%out: i32) { ... }
        rflow.reactor @Consumer(%in: f64) -> () { ... }
        rflow.reactor @Main() {
          ...
          rflow.connection @p::@out -> @c::@in   // ERROR: i32 vs f64
        }
        ```
    }];
    
    let constructor = "mlir::rflow::createConnectionTypeCheckPass()";
}

//===----------------------------------------------------------------------===//
// RflowCyclicDependencyCheckPass
//===----------------------------------------------------------------------===//

def RflowCyclicDependencyCheckPass : Pass<"rflow-cyclic-dependency-check"> {
    let summary = "Detect cyclic dependencies between reactor instances";
    
    let description = [{
        This pass builds a directed graph of reactor instance connections
        and checks for cycles using DFS. A cycle indicates a causality
        loop that could cause deadlock at runtime.
        
        Example error:
```
        error: cyclic dependency detected: @a -> @b -> @a
```
    }];
    
    let constructor = "mlir::rflow::createCyclicDependencyCheckPass()";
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
