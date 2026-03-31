// RUN: rflow-opt --verify-diagnostics %s

// TEST: YieldOp — reaction declared to return i32 but yields nothing.
// Models a sensor reactor that should produce a temperature value on @out
// but forgets to yield the computed value.
rflow.reactor @TestReturnCount(%in: !rflow.input<i32>) -> (%out: !rflow.output<i32>) {
    rflow.trigger @t timer (0, 1 sec)
    rflow.reaction @send() -> i32 {
        // expected-error @below {{returns 0 values but reaction '@send' expects 1 return values}}
        rflow.yield
    } {triggers = [@t]}
}

// TEST: YieldOp — reaction declared void but yields an extra i32 value.
// Models a logger reactor that should only print the input but mistakenly
// tries to return a value.
rflow.reactor @TestReturnExtra(%in: !rflow.input<i32>) {
    rflow.trigger @t timer (0, 1 sec)
    rflow.reaction @handle() {
        %c = arith.constant 42 : i32
        // expected-error @below {{returns 1 values but reaction '@handle' expects 0 return values}}
        rflow.yield %c : i32
    } {triggers = [@t]}
}

// TEST: YieldOp — reaction declared to return i32 but yields f32.
// Models a converter reactor where the reaction accidentally returns the
// wrong numeric type.
rflow.reactor @TestReturnType(%in: !rflow.input<i32>) -> (%out: !rflow.output<i32>) {
    rflow.trigger @t timer (0, 1 sec)
    rflow.reaction @send() -> i32 {
        %c = arith.constant 3.14 : f32
        // expected-error @below {{return value #0 type mismatch: got 'f32' but reaction '@send' expects 'i32'}}
        rflow.yield %c : f32
    } {triggers = [@t]}
}

// TEST: TriggerOp — reactor with two startup triggers.
// Models an initialisation reactor that mistakenly declares two startup
// triggers, which is not allowed.
rflow.reactor @TestStartupDup(%in: !rflow.input<i32>) -> (%out: !rflow.output<i32>) {
    // expected-error @below {{reactor '@TestStartupDup' has multiple startup triggers (at most one allowed)}}
    rflow.trigger @init1 startup
    rflow.trigger @init2 startup
}

// TEST: TriggerOp — timer with negative offset.
// Models a periodic reactor where the programmer mistakenly sets a
// negative offset, which violates the time model.
rflow.reactor @TestTimerNeg(%in: !rflow.input<i32>) -> (%out: !rflow.output<i32>) {
    // expected-error @below {{timer offset cannot be negative, got -1}}
    rflow.trigger @t timer (-1 sec, 1 sec)
}

// TEST: Multiple top-level reactors.
// Only one reactor with no ports is allowed per module.
// expected-error @below {{only one top-level reactor}}
rflow.reactor @TopA() {
}
// expected-error @below {{only one top-level reactor}}
rflow.reactor @TopB() {
}