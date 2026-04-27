// RUN: rflow-opt --rflow-reactor-graph %s
//
// Test for ReactorGraphPass - prints reactor instance topology

rflow.reactor @Sender outputs(%out: !rflow.output<i32>) {
    %t   = rflow.timer(0, 1 sec) : !rflow.timer
    %val = rflow.reaction @send(%t) -> i32 {
        %c = arith.constant 42 : i32
        rflow.yield %c : i32
    }
    rflow.output %val to %out : i32 -> !rflow.output<i32>
}

rflow.reactor @Receiver inputs(%in: !rflow.input<i32>) {
    rflow.reaction @handle(%in) {
        %v = rflow.input %in : !rflow.input<i32> -> i32
        rflow.print %v : i32
        rflow.yield
    }
}

rflow.reactor @Filter inputs(%in: !rflow.input<i32>) outputs(%out: !rflow.output<i32>) {
    %val = rflow.reaction @process(%in) -> i32 {
        %v = rflow.input %in : !rflow.input<i32> -> i32
        rflow.yield %v : i32
    }
    rflow.output %val to %out : i32 -> !rflow.output<i32>
}

rflow.reactor @Main() main {
    rflow.instance @Sender as @s
    rflow.instance @Receiver as @r
    rflow.connect @s output("out") -> @r input("in") : i32

    rflow.instance @Sender as @src
    rflow.instance @Filter as @f1
    rflow.instance @Filter as @f2
    rflow.instance @Receiver as @sink1
    rflow.instance @Receiver as @sink2
    rflow.connect @src output("out") -> @f1 input("in") : i32
    rflow.connect @f1 output("out") -> @sink1 input("in") : i32
    rflow.connect @src output("out") -> @f2 input("in") : i32
    rflow.connect @f2 output("out") -> @sink2 input("in") : i32
}