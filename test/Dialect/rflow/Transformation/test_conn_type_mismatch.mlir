// RUN: rflow-opt --verify-diagnostics %s
//
// Test that ConnectionOp::verify() catches type mismatches between connected
// ports. The verifier runs automatically on parse; no explicit pass needed.

rflow.reactor @IntProducer() -> (%out: i32) {
  rflow.output @out : i32
  rflow.trigger @t timer (0, 1 sec)
  rflow.reaction @send() -> i32 {
    %c = arith.constant 42 : i32
    rflow.return %c : i32
  } {triggers = [@t]}
}

rflow.reactor @FloatConsumer(%in: f64) -> () {
  rflow.input @in : f64
  rflow.reaction @handle(%v: f64) {
    rflow.return
  } {triggers = [@in]}
}

// Connection @p::@out (i32) -> @c::@in (f64) - type mismatch, verifier error
rflow.reactor @BadMain() -> () {
  %p_out = rflow.instance @IntProducer as @p() : () -> i32
  %cast = rflow.cast %p_out : i32 to f64
  rflow.instance @FloatConsumer as @c(%cast) : (f64) -> ()
  // expected-error @below {{connection type mismatch}}
  rflow.connection @p::@out -> @c::@in
}
