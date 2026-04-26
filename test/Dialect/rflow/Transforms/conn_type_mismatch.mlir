// RUN: rflow-opt %s
//
// Test that ConnectOp parses correctly even with mismatched port types.
// Type checking is not enforced at the dialect level currently.

rflow.reactor @IntProducer outputs(%out: !rflow.output<i32>) {
    %t   = rflow.timer(0, 1 sec) : !rflow.timer
    %val = rflow.reaction @send(%t_arg: !rflow.timer) -> i32 {
        %c = arith.constant 42 : i32
        rflow.yield %c : i32
    }
    rflow.output %val to %out : i32 -> !rflow.output<i32>
}

rflow.reactor @FloatConsumer inputs(%in: !rflow.input<f64>) {
    rflow.reaction @handle(%port: !rflow.input<f64>) {
        %v = rflow.input %port : !rflow.input<f64> -> f64
        rflow.yield
    }
}

rflow.reactor @BadMain() main {
    rflow.instance @IntProducer as @p
    rflow.instance @FloatConsumer as @c
    rflow.connect @p output("out") -> @c input("in") : i32
}