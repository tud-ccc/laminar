// Test: cyclic dependency detection

lf.reactor @A(%in: i32) -> (%out: i32) {
  lf.input @in : i32
  lf.output @out : i32
  lf.reaction @forward(%v: i32) -> i32 {
    lf.return %v : i32
  } {triggers = [@in]}
}

// Cycle: a -> b -> a (via symbolic connections only)
lf.reactor @CyclicMain() -> () {
  %a_out = lf.instance @A as @a() : () -> i32
  %b_out = lf.instance @A as @b() : () -> i32
  lf.connection @a::@out -> @b::@in
  lf.connection @b::@out -> @a::@in
}