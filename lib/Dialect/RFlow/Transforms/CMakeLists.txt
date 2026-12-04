add_mlir_conversion_library(RFlowTransforms
    RFlowToQSRIR/RFlowToQSRIR.cpp
    RFlowToQSRIR/qsrir.cpp
    RFlowToQSRIR/rfg.cpp
    RFlowToQSRIR/rflow_analysis.cpp
    RFlowToQSRIR/rsg.cpp
    RFlowToQSRIR/scheduler.cpp
    RFlowToQSRIR/ssfa.cpp

    DEPENDS
    RFlowTransformsIncGen

    LINK_COMPONENTS
    Core
    Support

    LINK_LIBS PUBLIC
    MLIRLLVMDialect
    MLIRFuncDialect
    MLIRMemRefDialect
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