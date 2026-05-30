// RUN: rflow-opt --verify-diagnostics %s
//
// Test that ConnectOp parses correctly even with mismatched port types.
// Type checking is not enforced at the dialect level currently.

rflow.reactor @IntProducer outputs(%out: !rflow.output<i32>) {
    %t   = rflow.timer(0, 1 sec) : !rflow.timer
    %val = rflow.reaction @send
        triggers(%t: !rflow.timer)
        observes()
        sources()
        -> i32 {
        %c = arith.constant 42 : i32
        rflow.yield %c : i32
    }
    rflow.output %val to %out : i32 -> !rflow.output<i32>
}

rflow.reactor @FloatConsumer inputs(%in: !rflow.input<f64>) {
    rflow.reaction @handle
        triggers(%in: !rflow.input<f64>)
        observes()
        sources() {
        %v = rflow.input %in : !rflow.input<f64> -> f64
        rflow.yield
    }
}

rflow.deployment @BadMain {
    rflow.instance @IntProducer as @p
    rflow.instance @FloatConsumer as @c
    // expected-error @below {{port type mismatch}}
    rflow.connect @p output(0) -> @c input(0) : i32
}