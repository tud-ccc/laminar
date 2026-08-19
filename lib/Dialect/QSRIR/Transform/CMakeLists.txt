add_mlir_library(QSRIROptimizations
    Optimizations/NoAwaitAfterSignal.cpp
    Optimizations/SignalBeforeAwait.cpp
    Optimizations/DeadSyncPoints.cpp
    Optimizations/StoreBeforeLoad.cpp
    Optimizations/DeadContainers.cpp
    Optimizations/RedundantSignals.cpp

    DEPENDS
    QSRIRIncGen

    LINK_COMPONENTS
    Core
    Support

    LINK_LIBS PUBLIC
    MLIRIR
    MLIRPass
    MLIRTransforms
    MLIRSupport
    QSRIRIR
)