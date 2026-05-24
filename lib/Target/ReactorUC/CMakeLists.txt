add_mlir_translation_library(RFlowTargetReactorUC
    start_point.cpp
    code_generator.cpp
    elements/federate.cpp
    elements/reactor.cpp
    elements/action.cpp
    elements/reaction.cpp
    elements/input.cpp
    TranslateRegistration.cpp

    LINK_LIBS PUBLIC
    RFlowIR
    RFlowCodeGen
    MLIRTranslateLib
    MLIRIR
    MLIRSupport
)
