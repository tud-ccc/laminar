//===- Passes.td - qsrir dialect pass definitions ---------*- tablegen -*-===//
//
// This is the definitions file for the qsrir dialect transformation passes.
//
//===----------------------------------------------------------------------===//

#ifndef QSRIR_PASSES_TD
#define QSRIR_PASSES_TD

include "mlir/Pass/PassBase.td"

//===----------------------------------------------------------------------===//
// NoAwaitAfterSignal
//===----------------------------------------------------------------------===//

def NoAwaitAfterSignal: Pass<"no-await-after-signal"> {
    let summary = "Removes signals and awaits on intra-thread sync points (sp_X_X)";

    let description = [{
        A thread never needs to synchronize with itself. Any qsrir.sync_point
        whose name follows the sp_<n>_<n> pattern (same source and destination
        core) can have all of its signal and await uses safely removed.
    }];

    let constructor = "mlir::qsrir::createNoAwaitAfterSignal()";

    let dependentDialects = [
        "mlir::LLVM::LLVMDialect",
        "mlir::func::FuncDialect",
        "mlir::qsrir::QSRIRDialect"
    ];
}

//===----------------------------------------------------------------------===//
// RedundantSignals
//===----------------------------------------------------------------------===//

def RedundantSignals: Pass<"redundant-signals"> {
    let summary = "Removes all redundant signals to the same syncpoint";

    let description = [{

    }];

    let constructor = "mlir::qsrir::createRedundantSignals()";

    let dependentDialects = [
        "mlir::LLVM::LLVMDialect",
        "mlir::func::FuncDialect",
        "mlir::qsrir::QSRIRDialect"
    ];
}

//===----------------------------------------------------------------------===//
// SignalBeforeAwait
//===----------------------------------------------------------------------===//

def SignalBeforeAwait: Pass<"signal-before-await"> {
    let summary = "Removes all occurances of signals before awaits for the same sync point";

    let description = [{
        Given a qsrir.signal %x0 before a qsrir.await %x0, with notthing of importance happening
        between those two statements, they are removed
    }];

    let constructor = "mlir::qsrir::createSignalBeforeAwait()";

    let dependentDialects = [
        "mlir::LLVM::LLVMDialect",
        "mlir::func::FuncDialect",
        "mlir::qsrir::QSRIRDialect"
    ];
}


//===----------------------------------------------------------------------===//
// DeadSyncPoints
//===----------------------------------------------------------------------===//

def DeadSyncPoints: Pass<"dead-sync-points"> {
    let summary = "Removes all unused sync point";

    let description = [{
        If there is no await or signal on a sync point, this sync point can be savely removed.
    }];

    let constructor = "mlir::qsrir::createDeadSyncPoints()";

    let dependentDialects = [
        "mlir::LLVM::LLVMDialect",
        "mlir::func::FuncDialect",
        "mlir::qsrir::QSRIRDialect"
    ];
}



//===----------------------------------------------------------------------===//
// SignalBeforeAwait
//===----------------------------------------------------------------------===//

def StoreBeforeLoad: Pass<"store-before-load"> {
    let summary = "Removes all occurances of stores before loeads for the same container";

    let description = [{
        Given a qsrir.store %x0, %x1 before a %x2 = qsrir.await %x0, with notthing of importance happening
        between those two statements, they are removed
    }];

    let constructor = "mlir::qsrir::createStoreBeforeLoad()";

    let dependentDialects = [
        "mlir::LLVM::LLVMDialect",
        "mlir::func::FuncDialect",
        "mlir::qsrir::QSRIRDialect"
    ];
}

//===----------------------------------------------------------------------===//
// DeadContainers
//===----------------------------------------------------------------------===//

def DeadContainers: Pass<"dead-containers"> {
    let summary = "Removes all unused containers";

    let description = [{
        If no qsrir.store or qsrir.load accesses a container it can be savely removed.
    }];

    let constructor = "mlir::qsrir::createDeadContainers()";

    let dependentDialects = [
        "mlir::LLVM::LLVMDialect",
        "mlir::func::FuncDialect",
        "mlir::qsrir::QSRIRDialect"
    ];
}


//===----------------------------------------------------------------------===//
// LowerQSRIR
//===----------------------------------------------------------------------===//

def LowerQSRIR: Pass<"lower-qsrir"> {
    let summary = "Lower QSRIR ops to memref, arith, func, and scf dialects";

    let description = [{
        Lowers all QSRIR-specific ops to standard MLIR dialects:
          - qsrir.container  → two memref.global ops (data + has_value flag)
          - qsrir.sync_point → memref.global with an i32 counter (init 0)
          - qsrir.signal     → memref.atomic_rmw addi on the counter
          - qsrir.await      → scf.while spin-loop + memref.atomic_rmw decrement
          - qsrir.is_some    → memref.load on the flag global
          - qsrir.store      → memref.store to data + flag globals
          - qsrir.load       → memref.load from the data global
          - qsrir.execute    → func.call

        Run mlir-opt --convert-scf-to-cf after this pass to finish lowering.
    }];

    let constructor = "mlir::qsrir::createLowerQSRIRPass()";

    let dependentDialects = [
        "mlir::arith::ArithDialect",
        "mlir::func::FuncDialect",
        "mlir::memref::MemRefDialect",
        "mlir::scf::SCFDialect",
        "mlir::LLVM::LLVMDialect",
        "mlir::qsrir::QSRIRDialect"
    ];
}

//===----------------------------------------------------------------------===//
// LowerReactorUC
//===----------------------------------------------------------------------===//

def QSRIRToReactorUC: Pass<"qsrir-to-reactor-uc"> {
    let summary = "Lower QSRIR ops to C code that can be feed into reactor-uc static scheduler";

    let description = [{
        Run mlir-opt --convert-scf-to-cf after this pass to finish lowering.
    }];

    let constructor = "mlir::qsrir::createQSRIRToReactorUCPass()";

    let dependentDialects = [
        "mlir::arith::ArithDialect",
        "mlir::func::FuncDialect",
        "mlir::scf::SCFDialect",
        "mlir::qsrir::QSRIRDialect"
    ];
}


//===----------------------------------------------------------------------===//
// InjectReactionBodies
//===----------------------------------------------------------------------===//

def InjectReactionBodies: Pass<"inject-reaction-bodies", "mlir::ModuleOp"> {
    let summary = "Inline reaction body definitions from a compiled .ll file into the QSRIR schedule";

    let description = [{
        Reads a compiled LLVM IR file (produced by clang from emit-reaction-bodies output),
        imports it into MLIR LLVM dialect, and for every llvm.func definition whose name
        matches an external declaration in the current module, clones the body and all
        referenced globals into the current module.

        Run after --mlir-to-llvm so both modules are in pure LLVM dialect.

        Example:
          rflow-opt --rflow-to-qsrir --qsrir-to-mlir --mlir-to-llvm \
                    --inject-reaction-bodies="file=reaction-bodies.ll" input.mlir
    }];

    let constructor = "mlir::qsrir::createInjectReactionBodiesPass()";

    let options = [
        Option<"file", "file", "std::string", /*default=*/"\"\"",
               "Path to the .ll file containing compiled reaction body definitions">
    ];

    let dependentDialects = [
        "mlir::LLVM::LLVMDialect",
        "mlir::DLTIDialect"
    ];
}

#endif // QSRIR_PASSES_TD
