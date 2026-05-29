add_mlir_library(RFlowCodeGen
    federate_instance.cpp

    LINK_LIBS PUBLIC
    RFlowIR
    MLIRIR
    MLIRSupport
)
