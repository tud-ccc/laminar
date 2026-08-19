add_mlir_library(QSRIROptimizations
    Optimizations/SignalBeforeAwait.cpp
    Optimizations/DeadSyncPoints.cpp
    Optimizations/StoreBeforeLoad.cpp
    Optimizations/DeadContainers.cpp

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