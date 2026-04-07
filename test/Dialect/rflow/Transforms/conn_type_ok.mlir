// RUN: rflow-opt %s
//
// Test that ConnectionOp::verify() accepts connections where source and
// destination port types match. Parsing should succeed with no errors.

rflow.reactor @Sender() -> (%out: !rflow.output<i32>) {
  rflow.trigger @t timer (0, 1 sec)
  rflow.reaction @send() -> i32 {
    %c = arith.constant 42 : i32
    rflow.yield %c : i32
  } {triggers = [@t]}
}

rflow.reactor @Receiver(%in: !rflow.input<i32>) -> () {
  rflow.reaction @handle(%v: i32) {
    rflow.yield
  } {triggers = [@in]}
}

rflow.reactor @Filter(%in: !rflow.input<i32>) -> (%out: !rflow.output<i32>) {
  rflow.reaction @process(%v: i32) -> i32 {
    rflow.yield %v : i32
  } {triggers = [@in]}
}

// Top-level: simple i32->i32 connection and pipeline, all types match
rflow.reactor @Main() -> () {
  // Simple: Sender -> Receiver
  %s_out = rflow.instance @s of @Sender() : () -> i32
  rflow.instance @r of @Receiver(%s_out) : (i32) -> ()
  rflow.connection @s::@out -> @r::@in

  // Pipeline: Sender -> Filter -> Receiver
  %src_out = rflow.instance @src of @Sender() : () -> i32
  %f_out = rflow.instance @f of @Filter(%src_out) : (i32) -> i32
  rflow.instance @sink of @Receiver(%f_out) : (i32) -> ()
  rflow.connection @src::@out -> @f::@in
  rflow.connection @f::@out -> @sink::@in
}