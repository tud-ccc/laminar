// RUN: lf-opt --lf-connection-type-check %s 2>&1 | FileCheck %s
//
// Test for ConnectionTypeCheckPass - detects type mismatch in connections
// The SSA values are cast so the IR is valid, but the symbolic connection
// crosses i32 output -> f64 input, which this pass should catch.

lf.reactor @IntProducer() -> (%out: i32) {
  lf.output @out : i32
  lf.timer @t(0, 1 sec)
  lf.reaction @send() -> i32 {
    %c = arith.constant 42 : i32
    lf.return %c : i32
  } {triggers = [@t]}
}

lf.reactor @FloatConsumer(%in: f64) -> () {
  lf.input @in : f64
  lf.reaction @handle(%v: f64) {
    lf.return
  } {triggers = [@in]}
}

// Connection @p::@out (i32) -> @c::@in (f64) = TYPE MISMATCH
// CHECK: error: connection type mismatch
lf.reactor @BadMain() -> () {
  %p_out = lf.instance @IntProducer as @p() : () -> i32
  %cast = lf.cast %p_out : i32 to f64
  lf.instance @FloatConsumer as @c(%cast) : (f64) -> ()
  lf.connection @p::@out -> @c::@in
}
