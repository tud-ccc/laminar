// RUN: lf-opt --lf-dce %s
//
// Test for DeadCodeEliminationPass

// This reactor is never instantiated and has ports -> should be REMOVED
lf.reactor @Unused(%in: i32) -> (%out: i32) {
  lf.input @in : i32
  lf.output @out : i32
  lf.reaction @noop(%v: i32) -> i32 {
    lf.return %v : i32
  } {triggers = [@in]}
}

// This reactor IS instantiated -> should be KEPT
lf.reactor @Sender() -> (%out: i32) {
  lf.output @out : i32
  lf.timer @t(0, 1 sec)
  lf.state @counter : i32 = 0
  lf.state @unused_state : i32 = 99
  lf.action @unused_action logical
  lf.reaction @send() -> i32 {
    %v = lf.load @counter : i32
    %c = arith.constant 1 : i32
    %new = arith.addi %v, %c : i32
    lf.store @counter = %new : i32
    lf.return %new : i32
  } {triggers = [@t]}
}

// Top-level reactor (no inputs/outputs) -> always KEPT
lf.reactor @Main() {
  %s_out = lf.instance @Sender as @s() : () -> i32
}