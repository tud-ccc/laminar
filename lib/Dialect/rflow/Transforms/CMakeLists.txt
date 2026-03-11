add_mlir_conversion_library(MLIRRflowTransforms
    Passes.cpp
    DumpReactors.cpp
    ReactorGraph.cpp
    DeadCodeElimination.cpp

    DEPENDS
    MLIRRflowTransformsIncGen

    LINK_COMPONENTS
    Core

    LINK_LIBS PUBLIC
    MLIRDialectUtils
    MLIRTransformUtils
    MLIRBufferizationDialect
    MLIRIR
    MLIRPass
    MLIRTransforms
    MLIRSupport
)