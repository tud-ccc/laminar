// RUN: rflow-opt --verify-diagnostics %s
// TEST: TimerOp — Negative offset

rflow.reactor @Test() {
    // expected-error @below {{timer offset cannot be negative, got -1}}
    rflow.trigger @t timer (-1 sec, 1 sec)
}
