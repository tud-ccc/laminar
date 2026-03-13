// RUN: rflow-opt --verify-diagnostics %s
// TEST: StartupOp — Duplicate startup


rflow.reactor @Test() {
     // expected-error @below {{reactor '@Test' has multiple startup triggers (at most one allowed)}}
    rflow.trigger @init1 startup
    rflow.trigger @init2 startup
}
