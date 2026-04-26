// RUN: rflow-opt %s
//
// Test that ConnectOp::verify() accepts connections where source and
// destination port types match. Parsing should succeed with no errors.

rflow.reactor @Sender outputs(%out: !rflow.output<i32>) {
    %t   = rflow.timer(0, 1 sec) : !rflow.timer
    %val = rflow.reaction @send(%t_arg: !rflow.timer) -> i32 {
        %c = arith.constant 42 : i32
        rflow.yield %c : i32
    }
    rflow.output %val to %out : i32 -> !rflow.output<i32>
}

rflow.reactor @Receiver inputs(%in: !rflow.input<i32>) {
    rflow.reaction @handle(%port: !rflow.input<i32>) {
        %v = rflow.input %port : !rflow.input<i32> -> i32
        rflow.yield
    }
}

rflow.reactor @Filter inputs(%in: !rflow.input<i32>) outputs(%out: !rflow.output<i32>) {
    %val = rflow.reaction @process(%port: !rflow.input<i32>) -> i32 {
        %v = rflow.input %port : !rflow.input<i32> -> i32
        rflow.yield %v : i32
    }
    rflow.output %val to %out : i32 -> !rflow.output<i32>
}

// Top-level: simple i32->i32 connection and pipeline, all types match
rflow.reactor @Main() main {
    // Simple: Sender -> Receiver
    rflow.instance @Sender as @s
    rflow.instance @Receiver as @r
    rflow.connect @s output("out") -> @r input("in") : i32

    // Pipeline: Sender -> Filter -> Receiver
    rflow.instance @Sender as @src
    rflow.instance @Filter as @f
    rflow.instance @Receiver as @sink
    rflow.connect @src output("out") -> @f input("in") : i32
    rflow.connect @f output("out") -> @sink input("in") : i32
}