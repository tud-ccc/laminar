add_mlir_library(QSRIROptimizations
    Optimizations/NoAwaitAfterSignal.cpp
    Optimizations/SignalBeforeAwait.cpp
    Optimizations/StoreBeforeLoad.cpp
    Optimizations/RedundantSignals.cpp
    Optimizations/VerifySyncPoints.cpp
    Lowering/QSRIRToMLIR.cpp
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