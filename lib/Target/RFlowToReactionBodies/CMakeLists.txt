add_mlir_translation_library(RFlowTargetReactionBodies
    start_point.cpp
    TranslateRegistration.cpp

    LINK_LIBS PUBLIC
    RFlowIR
    RFlowCodeGen
    MLIRTranslateLib
    MLIREmitCDialect

    # Standard MLIR dependencies
    MLIRIR
    MLIRSupport
    MLIRControlFlowDialect
)
