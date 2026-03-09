// Test: cyclic dependency detection

rflow.reactor @A(%in: i32) -> (%out: i32) {
  rflow.input @in : i32
  rflow.output @out : i32
  rflow.reaction @forward(%v: i32) -> i32 {
    rflow.return %v : i32
  } {triggers = [@in]}
}

// Cycle: a -> b -> a (via symbolic connections only)
rflow.reactor @CyclicMain() -> () {
  %a_out = rflow.instance @A as @a() : () -> i32
  %b_out = rflow.instance @A as @b() : () -> i32
  rflow.connection @a::@out -> @b::@in
  rflow.connection @b::@out -> @a::@in
}