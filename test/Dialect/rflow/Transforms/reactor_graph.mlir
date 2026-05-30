// RUN: rflow-opt --rflow-reactor-graph %s
//
// Test for ReactorGraphPass - prints reactor instance topology

rflow.reactor @Sender outputs(%out: !rflow.output<i32>) {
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

rflow.reactor @Receiver inputs(%in: !rflow.input<i32>) {
    rflow.reaction @handle
        triggers(%in: !rflow.input<i32>)
        observes()
        sources() {
        %v = rflow.input %in : !rflow.input<i32> -> i32
        rflow.print %v : i32
        rflow.yield
    }
}

rflow.reactor @Filter inputs(%in: !rflow.input<i32>) outputs(%out: !rflow.output<i32>) {
    %val = rflow.reaction @process
        triggers(%in: !rflow.input<i32>)
        observes()
        sources()
        -> i32 {
        %v = rflow.input %in : !rflow.input<i32> -> i32
        rflow.yield %v : i32
    }
    rflow.output %val to %out : i32 -> !rflow.output<i32>
}

rflow.deployment @Main {
    rflow.instance @Sender as @s
    rflow.instance @Receiver as @r
    rflow.connect @s output(0) -> @r input(0) : i32

    rflow.instance @Sender as @src
    rflow.instance @Filter as @f1
    rflow.instance @Filter as @f2
    rflow.instance @Receiver as @sink1
    rflow.instance @Receiver as @sink2
    rflow.connect @src output(0) -> @f1 input(0) : i32
    rflow.connect @f1 output(0) -> @sink1 input(0) : i32
    rflow.connect @src output(0) -> @f2 input(0) : i32
    rflow.connect @f2 output(0) -> @sink2 input(0) : i32
}