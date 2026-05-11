add_mlir_translation_library(RFlowTargetReactorUC
    ReactorUC.cpp
    TranslateRegistration.cpp

    LINK_LIBS PUBLIC
    RFlowIR
    RFlowCodeGen
    MLIRTranslateLib
    MLIRIR
    MLIRSupport
)
