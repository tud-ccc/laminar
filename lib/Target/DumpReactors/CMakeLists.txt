add_mlir_translation_library(MLIRRflowTargetDumpReactors
    DumpReactors.cpp
    TranslateRegistration.cpp
    LINK_LIBS PUBLIC
    MLIRRflowDialect
    MLIRIR
    MLIRSupport
    MLIRTranslateLib
)