// RUN: rflow-opt --verify-diagnostics %s

// TEST: ReturnOp — wrong number of return values
rflow.reactor @TestReturnCount() {
    rflow.trigger @t timer (0, 1 sec)
    rflow.reaction @send() -> i32 {
        // expected-error @below {{returns 0 values but reaction '@send' expects 1 return values}}
        rflow.yield
    } {triggers = [@t]}
}

// TEST: ReturnOp — redundant return value
rflow.reactor @TestReturnExtra() {
    rflow.trigger @t timer (0, 1 sec)
    rflow.reaction @handle() {
        %c = arith.constant 42 : i32
        // expected-error @below {{returns 1 values but reaction '@handle' expects 0 return values}}
        rflow.yield %c : i32
    } {triggers = [@t]}
}

// TEST: ReturnOp — return type mismatch
rflow.reactor @TestReturnType() {
    rflow.trigger @t timer (0, 1 sec)
    rflow.reaction @send() -> i32 {
        %c = arith.constant 3.14 : f32
        // expected-error @below {{return value #0 type mismatch: got 'f32' but reaction '@send' expects 'i32'}}
        rflow.yield %c : f32
    } {triggers = [@t]}
}

// TEST: TriggerOp — duplicate startup
rflow.reactor @TestStartupDup() {
    // expected-error @below {{reactor '@TestStartupDup' has multiple startup triggers (at most one allowed)}}
    rflow.trigger @init1 startup
    rflow.trigger @init2 startup
}

// TEST: TriggerOp — negative timer offset
rflow.reactor @TestTimerNeg() {
    // expected-error @below {{timer offset cannot be negative, got -1}}
    rflow.trigger @t timer (-1 sec, 1 sec)
}