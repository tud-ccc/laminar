// RUN: rflow-opt %s
//
// Test that ConnectionOp::verify() accepts connections where source and
// destination port types match. Parsing should succeed with no errors.

rflow.reactor @Sender() -> (%out: i32) {
  rflow.output @out : i32
  rflow.trigger @t timer (0, 1 sec)
  rflow.reaction @send() -> i32 {
    %c = arith.constant 42 : i32
    rflow.return %c : i32
  } {triggers = [@t]}
}

rflow.reactor @Receiver(%in: i32) -> () {
  rflow.input @in : i32
  rflow.reaction @handle(%v: i32) {
    rflow.return
  } {triggers = [@in]}
}

rflow.reactor @Filter(%in: i32) -> (%out: i32) {
  rflow.input @in : i32
  rflow.output @out : i32
  rflow.reaction @process(%v: i32) -> i32 {
    rflow.return %v : i32
  } {triggers = [@in]}
}

// Simple: i32 -> i32 (match)
rflow.reactor @Main() -> () {
  %s_out = rflow.instance @Sender as @s() : () -> i32
  rflow.instance @Receiver as @r(%s_out) : (i32) -> ()
  rflow.connection @s::@out -> @r::@in
}

// Pipeline: all i32 -> i32 (match)
rflow.reactor @Pipeline() -> () {
  %src_out = rflow.instance @Sender as @src() : () -> i32
  %f_out = rflow.instance @Filter as @f(%src_out) : (i32) -> i32
  rflow.instance @Receiver as @sink(%f_out) : (i32) -> ()
  rflow.connection @src::@out -> @f::@in
  rflow.connection @f::@out -> @sink::@in
}
