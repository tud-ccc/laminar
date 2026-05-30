// RUN: rflow-opt --canonicalize %s

// This reactor is never instantiated and has ports -> should be REMOVED
rflow.reactor @Unused inputs(%in: !rflow.input<i32>) outputs(%out: !rflow.output<i32>) {
    %t   = rflow.timer(0, 1 sec) : !rflow.timer
    %val = rflow.reaction @noop
        triggers(%t: !rflow.timer, %in: !rflow.input<i32>)
        observes()
        sources()
        -> i32 {
        %v = rflow.input %in : !rflow.input<i32> -> i32
        rflow.yield %v : i32
    }
    rflow.output %val to %out : i32 -> !rflow.output<i32>
}

// This reactor IS instantiated -> should be KEPT
rflow.reactor @Sender outputs(%out: !rflow.output<i32>) {
    %t       = rflow.timer(0, 1 sec) : !rflow.timer
    %counter = rflow.state @counter : i32 = 0
    %unused  = rflow.state @unused : i32 = 99
    %action  = rflow.action @action logical : !rflow.action

    %new = rflow.reaction @send
        triggers(%t: !rflow.timer)
        observes()
        sources()
        -> i32 {
        %v   = rflow.load %counter : i32 -> i32
        %c   = arith.constant 1 : i32
        %nxt = arith.addi %v, %c : i32
        rflow.store %nxt to %counter : i32 -> i32
        rflow.yield %nxt : i32
    }
    rflow.store %new to %counter : i32 -> i32
    rflow.output %new to %out : i32 -> !rflow.output<i32>
}

// Top-level main reactor -> always KEPT
rflow.deployment @Main {
    rflow.instance @Sender as @s
}