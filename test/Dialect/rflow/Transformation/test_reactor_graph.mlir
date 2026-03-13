// RUN: rflow-opt --rflow-reactor-graph %s
//
// Test for ReactorGraphPass - prints reactor instance topology

// Leaf reactor: Sender produces output
rflow.reactor @Sender() -> (%out: i32) {
  rflow.output @out : i32
  rflow.trigger @t timer (0, 1 sec)
  rflow.reaction @send() -> i32 {
    %c = arith.constant 42 : i32
    rflow.return %c : i32
  } {triggers = [@t]}
}

// Leaf reactor: Receiver consumes input
rflow.reactor @Receiver(%in: i32) -> () {
  rflow.input @in : i32
  rflow.reaction @handle(%v: i32) {
    rflow.print %v : i32
    rflow.return
  } {triggers = [@in]}
}

// Composite reactor: Main connects Sender to Receiver
rflow.reactor @Main() -> () {
  %s_out = rflow.instance @Sender as @s() : () -> i32
  rflow.instance @Receiver as @r(%s_out) : (i32) -> ()
  rflow.connection @s::@out -> @r::@in
}

// More complex topology: Pipeline with fan-out
rflow.reactor @Filter(%in: i32) -> (%out: i32) {
  rflow.input @in : i32
  rflow.output @out : i32
  rflow.reaction @process(%v: i32) -> i32 {
    rflow.return %v : i32
  } {triggers = [@in]}
}

rflow.reactor @Pipeline() -> () {
  %src_out = rflow.instance @Sender as @src() : () -> i32
  %f1_out = rflow.instance @Filter as @f1(%src_out) : (i32) -> i32
  %f2_out = rflow.instance @Filter as @f2(%src_out) : (i32) -> i32
  rflow.instance @Receiver as @sink1(%f1_out) : (i32) -> ()
  rflow.instance @Receiver as @sink2(%f2_out) : (i32) -> ()
  rflow.connection @src::@out -> @f1::@in
  rflow.connection @f1::@out -> @sink1::@in
  rflow.connection @src::@out -> @f2::@in
  rflow.connection @f2::@out -> @sink2::@in
}
