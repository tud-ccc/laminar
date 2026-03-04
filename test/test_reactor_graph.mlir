// RUN: lf-opt --lf-reactor-graph %s
//
// Test for ReactorGraphPass - prints reactor instance topology

// Leaf reactor: Sender produces output
lf.reactor @Sender() -> (%out: i32) {
  lf.output @out : i32
  lf.timer @t(0, 1 sec)
  lf.reaction @send() -> i32 {
    %c = arith.constant 42 : i32
    lf.return %c : i32
  } {triggers = [@t]}
}

// Leaf reactor: Receiver consumes input
lf.reactor @Receiver(%in: i32) -> () {
  lf.input @in : i32
  lf.reaction @handle(%v: i32) {
    lf.print %v : i32
    lf.return
  } {triggers = [@in]}
}

// Composite reactor: Main connects Sender to Receiver
lf.reactor @Main() -> () {
  %s_out = lf.instance @Sender as @s() : () -> i32
  lf.instance @Receiver as @r(%s_out) : (i32) -> ()
  lf.connection @s::@out -> @r::@in
}

// More complex topology: Pipeline with fan-out
lf.reactor @Filter(%in: i32) -> (%out: i32) {
  lf.input @in : i32
  lf.output @out : i32
  lf.reaction @process(%v: i32) -> i32 {
    lf.return %v : i32
  } {triggers = [@in]}
}

lf.reactor @Pipeline() -> () {
  %src_out = lf.instance @Sender as @src() : () -> i32
  %f1_out = lf.instance @Filter as @f1(%src_out) : (i32) -> i32
  %f2_out = lf.instance @Filter as @f2(%src_out) : (i32) -> i32
  lf.instance @Receiver as @sink1(%f1_out) : (i32) -> ()
  lf.instance @Receiver as @sink2(%f2_out) : (i32) -> ()
  lf.connection @src::@out -> @f1::@in
  lf.connection @f1::@out -> @sink1::@in
  lf.connection @src::@out -> @f2::@in
  lf.connection @f2::@out -> @sink2::@in
}
