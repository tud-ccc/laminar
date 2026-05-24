add_mlir_translation_library(RFlowTargetReactorUC
    start_point.cpp
    code_generator.cpp
    elements/federate.cpp
    elements/federate_instance.cpp
    elements/reactor.cpp
    elements/action.cpp
    elements/reaction.cpp
    TranslateRegistration.cpp

    LINK_LIBS PUBLIC
    RFlowIR
    RFlowCodeGen
    MLIRTranslateLib
    MLIRIR
    MLIRSupport
)
