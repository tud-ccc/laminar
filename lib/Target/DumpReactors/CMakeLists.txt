add_mlir_translation_library(RFlowTargetDumpReactors
        DumpReactors.cpp
        TranslateRegistration.cpp

    DEPENDS
        RFlowIR
    
    LINK_LIBS PUBLIC
        RFlowIR
        MLIRIR
        MLIRSupport
        MLIRTranslateLib
        MLIRArithDialect
)
