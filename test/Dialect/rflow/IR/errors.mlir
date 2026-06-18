// RUN: rflow-opt --verify-diagnostics %s

// TEST: TimerOp — negative offset.
rflow.reactor @TestTimerNeg inputs(%in: !rflow.input<i32>) {
    // expected-error @below {{timer offset cannot be negative}}
    %t = rflow.timer @t (-1, 1 sec) : !rflow.timer
}

// TEST: DeploymentOp — instantiated reactor type does not exist.
rflow.deployment @BadDeploy {
    // expected-error @below {{reactor type '@NonExistent' not found in module}}
    rflow.instance @NonExistent as @bad
}