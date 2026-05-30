// RUN: rflow-opt --verify-diagnostics %s

// TEST: YieldOp — reaction declared to return i32 but yields nothing.
rflow.reactor @TestReturnCount inputs(%in: !rflow.input<i32>) outputs(%out: !rflow.output<i32>) {
    %t = rflow.timer(0, 1 sec) : !rflow.timer
    %val = rflow.reaction @send
        triggers(%t: !rflow.timer)
        observes()
        sources()
        -> i32 {
        // expected-error @below {{returns 0 values but reaction '@send' expects 1 return values}}
        rflow.yield
    }
}

// TEST: YieldOp — reaction declared void but yields an extra i32 value.
rflow.reactor @TestReturnExtra inputs(%in: !rflow.input<i32>) {
    %t = rflow.timer(0, 1 sec) : !rflow.timer
    rflow.reaction @handle
        triggers(%t: !rflow.timer)
        observes()
        sources() {
        %c = arith.constant 42 : i32
        // expected-error @below {{returns 1 values but reaction '@handle' expects 0 return values}}
        rflow.yield %c : i32
    }
}

// TEST: YieldOp — reaction declared to return i32 but yields f32.
rflow.reactor @TestReturnType inputs(%in: !rflow.input<i32>) outputs(%out: !rflow.output<i32>) {
    %t = rflow.timer(0, 1 sec) : !rflow.timer
    %val = rflow.reaction @send
        triggers(%t: !rflow.timer)
        observes()
        sources()
        -> i32 {
        %c = arith.constant 3.14 : f32
        // expected-error @below {{return value #0 type mismatch: got 'f32' but reaction '@send' expects 'i32'}}
        rflow.yield %c : f32
    }
}

// TEST: TimerOp — negative offset.
rflow.reactor @TestTimerNeg inputs(%in: !rflow.input<i32>) {
    // expected-error @below {{timer offset cannot be negative}}
    %t = rflow.timer(-1, 1 sec) : !rflow.timer
}

// TEST: DeploymentOp — instantiated reactor type does not exist.
rflow.deployment @BadDeploy {
    // expected-error @below {{reactor type '@NonExistent' not found in module}}
    rflow.instance @NonExistent as @bad
}