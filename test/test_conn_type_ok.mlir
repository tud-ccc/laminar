// RUN: lf-opt --lf-connection-type-check %s
//
// Test for ConnectionTypeCheckPass - all connections have matching types
// This should pass without errors.

lf.reactor @Sender() -> (%out: i32) {
  lf.output @out : i32
  lf.timer @t(0, 1 sec)
  lf.reaction @send() -> i32 {
    %c = arith.constant 42 : i32
    lf.return %c : i32
  } {triggers = [@t]}
}

lf.reactor @Receiver(%in: i32) -> () {
  lf.input @in : i32
  lf.reaction @handle(%v: i32) {
    lf.return
  } {triggers = [@in]}
}

lf.reactor @Filter(%in: i32) -> (%out: i32) {
  lf.input @in : i32
  lf.output @out : i32
  lf.reaction @process(%v: i32) -> i32 {
    lf.return %v : i32
  } {triggers = [@in]}
}

// Simple: i32 -> i32 (match)
lf.reactor @Main() -> () {
  %s_out = lf.instance @Sender as @s() : () -> i32
  lf.instance @Receiver as @r(%s_out) : (i32) -> ()
  lf.connection @s::@out -> @r::@in
}

// Pipeline: all i32 -> i32 (match)
lf.reactor @Pipeline() -> () {
  %src_out = lf.instance @Sender as @src() : () -> i32
  %f_out = lf.instance @Filter as @f(%src_out) : (i32) -> i32
  lf.instance @Receiver as @sink(%f_out) : (i32) -> ()
  lf.connection @src::@out -> @f::@in
  lf.connection @f::@out -> @sink::@in
}

