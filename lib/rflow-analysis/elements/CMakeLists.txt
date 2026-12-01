add_mlir_library(RFlowCodeGen
    action.cpp
    input.cpp
    output.cpp
    reaction.cpp
    connect.cpp
    reactor.cpp
    instance.cpp
    upstream.cpp
    timer.cpp
    state.cpp
    LINK_LIBS PUBLIC
    RFlowIR
    MLIRIR
    MLIRSupport
)