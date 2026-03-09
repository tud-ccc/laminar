// RUN: rflow-opt --rflow-connection-type-check %s 2>&1 | FileCheck %s
//
// Test for ConnectionTypeCheckPass - detects type mismatch in connections
// The SSA values are cast so the IR is valid, but the symbolic connection
// crosses i32 output -> f64 input, which this pass should catch.

rflow.reactor @IntProducer() -> (%out: i32) {
  rflow.output @out : i32
  rflow.timer @t(0, 1 sec)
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

// Connection @p::@out (i32) -> @c::@in (f64) = TYPE MISMATCH
// CHECK: error: connection type mismatch
rflow.reactor @BadMain() -> () {
  %p_out = rflow.instance @IntProducer as @p() : () -> i32
  %cast = rflow.cast %p_out : i32 to f64
  rflow.instance @FloatConsumer as @c(%cast) : (f64) -> ()
  rflow.connection @p::@out -> @c::@in
}
