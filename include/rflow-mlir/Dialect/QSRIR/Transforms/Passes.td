//===- Passes.td - qsrir dialect pass definitions ---------*- tablegen -*-===//
//
// This is the definitions file for the qsrir dialect transformation passes.
//
//===----------------------------------------------------------------------===//

#ifndef QSRIR_PASSES_TD
#define QSRIR_PASSES_TD

include "mlir/Pass/PassBase.td"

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

#endif // QSRIR_PASSES_TD
