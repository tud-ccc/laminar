// RUN: rflow-opt %s
//
// Test that ConnectOp::verify() accepts connections where source and
// destination port types match. Parsing should succeed with no errors.

rflow.reactor @Sender outputs(%out: !rflow.output<i32>) {
    %t   = rflow.timer @t (0, 1 sec) : !rflow.timer
    rflow.reaction @send
        triggers(%t: !rflow.timer)
        observes()
        sources(%out: !rflow.output<i32>) {
        %c = arith.constant 42 : i32
        rflow.store %out, %c : !rflow.output<i32>, i32
    }
}

rflow.reactor @Receiver inputs(%in: !rflow.input<i32>) {
    rflow.reaction @handle
        triggers(%in: !rflow.input<i32>)
        observes()
        sources() {
        %v = rflow.load %in : !rflow.input<i32> -> i32
    }
}

rflow.reactor @Filter inputs(%in: !rflow.input<i32>) outputs(%out: !rflow.output<i32>) {
    rflow.reaction @process
        triggers(%in: !rflow.input<i32>)
        observes()
        sources(%out: !rflow.output<i32>) {
        %v = rflow.load %in : !rflow.input<i32> -> i32
        rflow.store %out, %v : !rflow.output<i32>, i32
    }
}

rflow.deployment @Main {
    rflow.instance @Sender as @s
    rflow.instance @Receiver as @r
    rflow.connect @s output(0) -> @r input(0) : i32

    rflow.instance @Sender as @src
    rflow.instance @Filter as @f
    rflow.instance @Receiver as @sink
    rflow.connect @src output(0) -> @f input(0) : i32
    rflow.connect @f output(0) -> @sink input(0) : i32
}