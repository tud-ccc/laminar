add_mlir_conversion_library(RFlowTransforms
    ReactorGraph.cpp
    RflowToQSRIR/RFlowToQSRIR.cpp

    DEPENDS
    RFlowTransformsIncGen

    LINK_COMPONENTS
    Core
    Support

    LINK_LIBS PUBLIC
    MLIRDialectUtils
    MLIRTransformUtils
    MLIRBufferizationDialect
    MLIRIR
    MLIRPass
    MLIRTransforms
    MLIRSupport
    RFlowIR
    QSRIRIR
)
