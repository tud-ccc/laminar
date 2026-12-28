add_mlir_dialect_library(RHPALIR
        RHPALBase.cpp
        RHPALOps.cpp

    DEPENDS
        RHPALIncGen

    LINK_LIBS PUBLIC
        MLIRIR
        MLIRParser
        MLIRSideEffectInterfaces
        MLIRLLVMDialect
)
