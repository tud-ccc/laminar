#include "TODO/Pong.h"
LF_DEFINE_OUTPUT_STRUCT(Pong, TODO, 0, void)
LF_DEFINE_REACTION_STRUCT(Pong, on_receive, 1)
LF_DEFINE_REACTION_STRUCT(Pong, on_finish, 1)

LF_REACTOR_CTOR_SIGNATURE_WITH_PARAMETERS(Reactor_Pong , OutputExternalCtorArgs *_out_external) {
    LF_REACTOR_CTOR_PREAMBLE();
    LF_PORT_INSTANCE(Pong, TODO, 1)
    LF_REACTION_INSTANCE(Pong, on_receive)
    LF_REACTION_INSTANCE(Pong, on_finish)
    void count;
}

