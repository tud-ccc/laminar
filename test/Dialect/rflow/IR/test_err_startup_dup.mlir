// RUN: rflow-opt --verify-diagnostics %s
// TEST: StartupOp — Duplicate startup


rflow.reactor @Test() {
     // expected-error @below {{reactor '@Test' has multiple startup triggers (at most one allowed)}}
    rflow.startup @init1
    rflow.startup @init2
}
