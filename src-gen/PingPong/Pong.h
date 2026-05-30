#ifndef LFC_GEN_PONG_H
#define LFC_GEN_PONG_H
#include "reactor-uc/reactor-uc.h"
#include "_lf_preamble.h"
LF_DEFINE_OUTPUT_STRUCT(Pong, TODO, 0, void)
LF_DEFINE_REACTION_STRUCT(Pong, on_receive, 1)
LF_DEFINE_REACTION_STRUCT(Pong, on_finish, 1)

typedef struct {
    LF_INITIALIZE_PORT(Pong, TODO, 1)
    LF_INITIALIZE_REACTION(Pong, on_receive, NEVER)
    LF_INITIALIZE_REACTION(Pong, on_finish, NEVER)
    LF_REACTOR_BOOKKEEPING_INSTANCES(2, 1, 0);
} Pong 

LF_REACTOR_CTOR_SIGNATURE_WITH_PARAMETERS(Reactor_Pong, OutputExternalCtorArgs *_out_external );
#endif // LFC_GEN_PONG_H