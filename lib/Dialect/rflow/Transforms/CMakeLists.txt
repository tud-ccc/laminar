add_mlir_conversion_library(MLIRRflowTransforms
    ReactorGraph.cpp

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