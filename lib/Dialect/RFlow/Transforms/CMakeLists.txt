add_mlir_conversion_library(RFlowTransforms
    RFlowToQSRIR/RFlowToQSRIR.cpp
    RFlowToQSRIR/hyperperiod.cpp
    RFlowToQSRIR/reactor_dag.cpp
    RFlowToQSRIR/ssfa.cpp
    RFlowToQSRIR/static_schedule_dag.cpp
    RFlowToQSRIR/qsrir_emitter.cpp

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