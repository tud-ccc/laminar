#include "TODO/PingPong.h"
LF_CHILD_REACTOR_INSTANCE(Reactor_Ping, ping, 1);
LF_CHILD_REACTOR_INSTANCE(Reactor_Pong, pong, 1);
LF_DEFINE_LOGICAL_CONNECTION_STRUCT(Reactor_PingPong,  conn_ping_send_0, 1);
LF_DEFINE_LOGICAL_CONNECTION_STRUCT(Reactor_PingPong,  conn_pong_send_0, 1);
LF_DEFINE_LOGICAL_CONNECTION_STRUCT(Reactor_PingPong,  conn_ping_finished_0, 1);

LF_REACTOR_CTOR_SIGNATURE_WITH_PARAMETERS(Reactor_PingPong , OutputExternalCtorArgs *_out_external) {
    LF_REACTOR_CTOR_PREAMBLE();
    LF_INITIALIZE_CHILD_REACTOR(Reactor_Ping, ping, 1);
    LF_INITIALIZE_CHILD_REACTOR(Reactor_Pong, pong, 1);
    LF_INITIALIZE_LOGICAL_CONNECTION(Reactor_PingPong, conn_ping_send_0, 1, 1);
    LF_INITIALIZE_LOGICAL_CONNECTION(Reactor_PingPong, conn_pong_send_0, 1, 1);
    LF_INITIALIZE_LOGICAL_CONNECTION(Reactor_PingPong, conn_ping_finished_0, 1, 1);
}

