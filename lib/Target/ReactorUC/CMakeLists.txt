add_mlir_translation_library(RFlowTargetReactorUC
    start_point.cpp
    rflow_context.cpp
    elements/reactor.cpp
    elements/action.cpp
    elements/reaction.cpp
    elements/reactioncinm.cpp
    elements/input.cpp
    elements/output.cpp
    elements/state.cpp
    elements/startup.cpp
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

