add_mlir_translation_library(RFlowTargetRFlowToReactorUC
    start_point.cpp
    rflow_context.cpp
    elements/reactor.cpp
    elements/action.cpp
    elements/reaction.cpp
    elements/input.cpp
    elements/output.cpp
    elements/state.cpp
    elements/startup.cpp
    elements/shutdown.cpp
    elements/timer.cpp
    elements/deployment.cpp
    elements/instance.cpp
    elements/connect.cpp
    elements/federate.cpp
    elements/parameter.cpp
    elements/preamble.cpp
    elements/make.cpp
    elements/cmake.cpp

    elements/entry_point.cpp
    util/c_conversion.cpp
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
