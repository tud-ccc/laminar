add_mlir_dialect_library(RFlowIR
        RFlowAttributes.cpp
        RFlowBase.cpp
        RFlowOps.cpp
        RFlowTypes.cpp

    DEPENDS
        RFlowIncGen

    LINK_LIBS PUBLIC
        MLIRIR
        MLIRParser
        MLIRSideEffectInterfaces
        RFlowEnums
        RFlowTransforms
)
