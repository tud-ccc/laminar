// RUN: rflow-opt --canonicalize %s

// This reactor is never instantiated and has ports -> should be REMOVED
rflow.reactor @Unused inputs(%in: !rflow.input<i32>) outputs(%out: !rflow.output<i32>) {
    %t   = rflow.timer @t (0, 1 sec) : !rflow.timer
    rflow.reaction @noop
        sources(%t: !rflow.timer, %in: !rflow.input<i32>)
        observes()
        effects(%out: !rflow.output<i32>) {
        %v = rflow.load %in : !rflow.input<i32> -> i32
        rflow.store %out, %v : !rflow.output<i32>, i32
    }
}

// This reactor IS instantiated -> should be KEPT
rflow.reactor @Sender outputs(%out: !rflow.output<i32>) {
    %t       = rflow.timer @t (0, 1 sec) : !rflow.timer
    %counter = rflow.state @counter : i32 = 0
    %unused  = rflow.state @unused : i32 = 99
    %action  = rflow.action @action logical : !rflow.action

    rflow.reaction @send
        sources(%t: !rflow.timer)
        observes()
        effects(%out: !rflow.output<i32>) {
        %v   = rflow.load %counter : i32 -> i32
        %c   = arith.constant 1 : i32
        %nxt = arith.addi %v, %c : i32
        rflow.store %counter, %nxt : i32, i32
        rflow.store %out, %nxt : !rflow.output<i32>, i32
    }
}

// Top-level main reactor -> always KEPT
rflow.deployment @Main {
    rflow.instance @Sender as @s
}
