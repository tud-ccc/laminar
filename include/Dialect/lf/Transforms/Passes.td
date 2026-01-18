#ifndef LF_PASSES_TD
#define LF_PASSES_TD

include "mlir/Pass/PassBase.td"

//===----------------------------------------------------------------------===//
// DumpReactorsPass
//===----------------------------------------------------------------------===//

def DumpReactorsPass : Pass<"lf-dump-reactors"> {
    let summary = "Dump information about all reactors";
    
    let description = [{
        This pass traverses the IR and prints information about all reactors,
        including their ports, state variables, timers, and reactions.
    }];
    
    let constructor = "mlir::lf::createDumpReactorsPass()";
}

#endif // LF_PASSES_TD