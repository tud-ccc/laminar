// RUN: rflow-opt --rflow-reactor-graph %s
//
// Test for ReactorGraphPass - prints reactor instance topology

rflow.reactor @Sender() -> (%out: !rflow.output<i32>) {
  rflow.trigger @t timer (0, 1 sec)
  rflow.reaction @send() -> i32 {
    %c = arith.constant 42 : i32
    rflow.yield %c : i32
  } {triggers = [@t]}
}

rflow.reactor @Receiver(%in: !rflow.input<i32>) -> () {
  rflow.reaction @handle(%v: i32) {
    rflow.print %v : i32
    rflow.yield
  } {triggers = [@in]}
}

rflow.reactor @Filter(%in: !rflow.input<i32>) -> (%out: !rflow.output<i32>) {
  rflow.reaction @process(%v: i32) -> i32 {
    rflow.yield %v : i32
  } {triggers = [@in]}
}

// Top-level: simple connection and fan-out pipeline
rflow.reactor @Main() -> () {
  // Simple: Sender -> Receiver
  %s_out = rflow.instance @s of @Sender() : () -> i32
  rflow.instance @r of @Receiver(%s_out) : (i32) -> ()
  rflow.connection @s::@out -> @r::@in

  // Fan-out: Sender -> Filter x2 -> Receiver x2
  %src_out = rflow.instance @src of @Sender() : () -> i32
  %f1_out = rflow.instance @f1 of @Filter(%src_out) : (i32) -> i32
  %f2_out = rflow.instance @f2 of @Filter(%src_out) : (i32) -> i32
  rflow.instance @sink1 of @Receiver(%f1_out) : (i32) -> ()
  rflow.instance @sink2 of @Receiver(%f2_out) : (i32) -> ()
  rflow.connection @src::@out -> @f1::@in
  rflow.connection @f1::@out -> @sink1::@in
  rflow.connection @src::@out -> @f2::@in
  rflow.connection @f2::@out -> @sink2::@in
}