add_mlir_conversion_library(RFlowTransforms
    ReactorGraph.cpp
    RflowToQSRIR/RFlowToQSRIR.cpp
    RflowToQSRIR/hyperperiod.cpp
    RflowToQSRIR/reactor_dag.cpp
    RflowToQSRIR/ssfa.cpp
    RflowToQSRIR/static_schedule_dag.cpp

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