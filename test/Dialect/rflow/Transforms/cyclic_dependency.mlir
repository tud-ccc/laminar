// RUN: rflow-opt --verify-diagnostics %s
//
// Test that ReactorOp::verify() detects cyclic dependencies between reactor
// instances. The verifier runs automatically on parse; no explicit pass needed.

rflow.reactor @A(%in: !rflow.input<i32>) -> (%out: !rflow.output<i32>){
  rflow.reaction @forward(%v: i32) -> i32 {
    rflow.yield %v : i32
  } {triggers = [@in]}
}

// Cycle: @a -> @b -> @a via symbolic connections
// expected-error @below {{cyclic dependency detected}}
rflow.reactor @CyclicMain() -> () {
  %a_out = rflow.instance @a of @A() : () -> i32
  %b_out = rflow.instance @b of @A() : () -> i32
  rflow.connection @a::@out -> @b::@in
  rflow.connection @b::@out -> @a::@in
}
