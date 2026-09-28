add_mlir_library(QSRIROptimizations
    Optimizations/NoAwaitAfterSignal.cpp
    Optimizations/SignalBeforeAwait.cpp
    Optimizations/DeadSyncPoints.cpp
    Optimizations/StoreBeforeLoad.cpp
    Optimizations/DeadContainers.cpp
    Optimizations/RedundantSignals.cpp
    Lowering/QSRIRToMLIR.cpp
    Lowering/QSRIRToReactorUC.cpp
    Lowering/InjectReactionBodies.cpp

    DEPENDS
    QSRIRIncGen

    LINK_COMPONENTS
    Core
    IRReader
    Support

    LINK_LIBS PUBLIC
    MLIRIR
    MLIRPass
    MLIRTransforms
    MLIRSupport
    MLIRArithDialect
    MLIRMemRefDialect
    MLIRFuncDialect
    MLIRSCFDialect
    MLIRLLVMDialect
    MLIRTargetLLVMIRImport
    MLIRDLTIDialect
    QSRIRIR
)