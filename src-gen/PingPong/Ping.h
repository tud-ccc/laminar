#ifndef LFC_GEN_PING_H
#define LFC_GEN_PING_H
#include "reactor-uc/reactor-uc.h"
#include "_lf_preamble.h"
LF_DEFINE_STARTUP_STRUCT(Ping, 0, 0)
LF_DEFINE_ACTION_STRUCT(Ping, serve, LOGICAL_ACTION, 2, 1, 2, 10, int)
LF_DEFINE_OUTPUT_STRUCT(Ping, TODO, 0, void)
LF_DEFINE_OUTPUT_STRUCT(Ping, TODO, 0, bool)
LF_DEFINE_REACTION_STRUCT(Ping, do_send, 2)
LF_DEFINE_REACTION_STRUCT(Ping, on_receive, 2)

typedef struct {
    LF_INITIALIZE_STARTUP(Ping)
    LF_INITIALIZE_ACTION(Ping, serve, MSEC(0), MSEC(0))
    LF_INITIALIZE_PORT(Ping, TODO, 1)
    LF_INITIALIZE_PORT(Ping, TODO, 1)
    LF_INITIALIZE_REACTION(Ping, do_send, NEVER)
    LF_INITIALIZE_REACTION(Ping, on_receive, NEVER)
    LF_REACTOR_BOOKKEEPING_INSTANCES(2, 4, 0);
} Ping 

LF_REACTOR_CTOR_SIGNATURE_WITH_PARAMETERS(Reactor_Ping, OutputExternalCtorArgs *_out_external );
#endif // LFC_GEN_PING_H