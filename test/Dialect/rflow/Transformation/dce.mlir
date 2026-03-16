// RUN: rflow-opt --canonicalize
//
// Test for DeadCodeEliminationPass

// This reactor is never instantiated and has ports -> should be REMOVED
rflow.reactor @Unused(%in: !rflow.input<i32>) -> (%out: !rflow.output<i32>) {
  rflow.reaction @noop(%v: i32) -> i32 {
    rflow.yield %v : i32
  } {triggers = [@in]}
}

// This reactor IS instantiated -> should be KEPT
rflow.reactor @Sender() -> (%out: !rflow.output<i32>) {
  rflow.trigger @t timer (0, 1 sec)
  rflow.state @counter : i32 = 0
  rflow.state @unused_state : i32 = 99
  rflow.action @unused_action logical
  rflow.reaction @send() -> i32 {
    %v = rflow.load @counter : i32
    %c = arith.constant 1 : i32
    %new = arith.addi %v, %c : i32
    rflow.store @counter = %new : i32
    rflow.yield %new : i32
  } {triggers = [@t]}
}

// Top-level reactor (no inputs/outputs) -> always KEPT
rflow.reactor @Main() {
  %s_out = rflow.instance @s of @Sender() : () -> i32
}