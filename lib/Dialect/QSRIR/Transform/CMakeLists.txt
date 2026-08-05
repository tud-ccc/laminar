add_mlir_conversion_library(QSRIRToC
    QSRIRToC/QSRIRToC.cpp

    DEPENDS
    RFlowTransformsIncGen

    LINK_COMPONENTS
    Core
    Support

    LINK_LIBS PUBLIC
    MLIRLLVMDialect
    MLIRFuncDialect
    MLIRDialectUtils
    MLIRTransformUtils
    MLIRBufferizationDialect
    MLIRIR
    MLIRPass
    MLIRTransforms
    MLIRSupport
    RFlowIR
    RFlowCodeGen
    QSRIRIR
)