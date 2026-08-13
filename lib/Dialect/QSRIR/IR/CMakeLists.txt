add_mlir_dialect_library(QSRIRIR
        QSRIRBase.cpp
        QSRIROps.cpp
        QSRIRTypes.cpp

    DEPENDS
        QSRIRIncGen

    LINK_LIBS PUBLIC
        MLIRIR
        MLIRParser
        MLIRSideEffectInterfaces
        RFlowIR
)
