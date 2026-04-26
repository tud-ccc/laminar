// RUN: rflow-opt --verify-diagnostics %s
//
// Test that ReactorOp::verify() detects cyclic dependencies between reactor
// instances. The verifier runs automatically on parse; no explicit pass needed.

rflow.reactor @A inputs(%in: !rflow.input<i32>) outputs(%out: !rflow.output<i32>) {
    %val = rflow.reaction @forward(%port: !rflow.input<i32>) -> i32 {
        %v = rflow.input %port : !rflow.input<i32> -> i32
        rflow.yield %v : i32
    }
    rflow.output %val to %out : i32 -> !rflow.output<i32>
}

// Cycle: @a -> @b -> @a via symbolic connections
// expected-error @below {{cyclic dependency detected}}
rflow.reactor @CyclicMain() main {
    rflow.instance @A as @a
    rflow.instance @A as @b
    rflow.connect @a output("out") -> @b input("in") : i32
    rflow.connect @b output("out") -> @a input("in") : i32
}