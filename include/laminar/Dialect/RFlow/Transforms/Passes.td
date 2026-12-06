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

    let options = [
        Option<"cores", "cores", "std::size_t", /*default=*/"1",
               "Number of cores to target when assigning reactions to the static schedule">,
        Option<"scheduler", "scheduler", "std::string", /*default=*/"\"greedy\"",
               "Scheduler algorithm: greedy | load-filling | external">,
        Option<"external_scheduler", "external-scheduler", "std::string", /*default=*/"\"\"",
               "Path to external scheduler binary (required when scheduler=external)">
    ];
}


#endif // RFLOW_PASSES_TD
