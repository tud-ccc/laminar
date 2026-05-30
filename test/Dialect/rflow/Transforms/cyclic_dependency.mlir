// RUN: rflow-opt --verify-diagnostics %s
//
// Test that ReactorOp::verify() detects cyclic dependencies between reactor
// instances. The verifier runs automatically on parse; no explicit pass needed.

rflow.reactor @A inputs(%in: !rflow.input<i32>) outputs(%out: !rflow.output<i32>) {
    %val = rflow.reaction @forward
        triggers(%in: !rflow.input<i32>)
        observes()
        sources()
        -> i32 {
        %v = rflow.input %in : !rflow.input<i32> -> i32
        rflow.yield %v : i32
    }
    rflow.output %val to %out : i32 -> !rflow.output<i32>
}

// Cycle: @a -> @b -> @a via symbolic connections
// expected-error @below {{cyclic dependency detected}}
rflow.reactor @CyclicMain() {
    rflow.instance @A as @a
    rflow.instance @A as @b
    rflow.connect @a output(0) -> @b input(0) : i32
    rflow.connect @b output(0) -> @a input(0) : i32
}