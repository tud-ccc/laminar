// RUN: rflow-opt %s -o /dev/null
// RUN: rflow-opt %s -o %t
// RUN: FileCheck %s < %t
// RUN: rflow-opt %t -o %t.roundtrip
// RUN: FileCheck %s < %t.roundtrip
//
// Verify symbol-based container access and synchronization, including round-trip.
// Reaction bodies are placeholders; this is not an executable benchmark.

module {
  func.func @PingPong_Ping_do_send() -> !qsrir.option<i64> {
    %0 = qsrir.none : <i64>
    return %0 : !qsrir.option<i64>
  }
  func.func @PingPong_Ping_on_receive(%arg0: !qsrir.option<i64>) -> !qsrir.option<i1> {
    %0 = qsrir.none : <i1>
    return %0 : !qsrir.option<i1>
  }
  func.func @PingPong_Pong_on_receive(%arg0: !qsrir.option<i64>) -> !qsrir.option<i64> {
    %0 = qsrir.none : <i64>
    return %0 : !qsrir.option<i64>
  }
  func.func @PingPong_Pong_on_finish(%arg0: !qsrir.option<i1>) {
    return
  }
  qsrir.sync_point @sp_1_0
  qsrir.container @c0 : i64
  qsrir.container @c1 : i1
  qsrir.container @c2 : i64
  func.func @schedule_0() {
    %0 = qsrir.needs_exec()
    scf.if %0 {
      %11 = qsrir.execute @PingPong_Ping_do_send() : () -> !qsrir.option<i64>
      qsrir.store %11 -> @c0 : !qsrir.option<i64>
    }
    %2 = qsrir.is_some @c0
    %3 = qsrir.needs_exec(%2)
    scf.if %3 {
      %11 = qsrir.load @c0 : -> <i64>
      %12 = qsrir.execute @PingPong_Pong_on_receive(%11) : (!qsrir.option<i64>) -> !qsrir.option<i64>
      qsrir.store %12 -> @c2 : !qsrir.option<i64>
    }
    qsrir.await @sp_1_0
    %6 = qsrir.is_some @c2
    %7 = qsrir.needs_exec(%6)
    scf.if %7 {
      %11 = qsrir.load @c2 : -> <i64>
      %12 = qsrir.execute @PingPong_Ping_on_receive(%11) : (!qsrir.option<i64>) -> !qsrir.option<i1>
      qsrir.store %12 -> @c1 : !qsrir.option<i1>
    }
    qsrir.signal @sp_1_0
    %9 = qsrir.is_some @c1
    %10 = qsrir.needs_exec(%9)
    scf.if %10 {
      %11 = qsrir.load @c1 : -> <i1>
      qsrir.execute @PingPong_Pong_on_finish(%11) : (!qsrir.option<i1>) -> ()
    }
    qsrir.signal @sp_1_0
    return
  }
  func.func @schedule_1() {
    %0 = qsrir.needs_exec()
    scf.if %0 {
      %11 = qsrir.execute @PingPong_Ping_do_send() : () -> !qsrir.option<i64>
      qsrir.store %11 -> @c0 : !qsrir.option<i64>
    }
    %2 = qsrir.is_some @c0
    %3 = qsrir.needs_exec(%2)
    scf.if %3 {
      %11 = qsrir.load @c0 : -> <i64>
      %12 = qsrir.execute @PingPong_Pong_on_receive(%11) : (!qsrir.option<i64>) -> !qsrir.option<i64>
      qsrir.store %12 -> @c2 : !qsrir.option<i64>
    }
    qsrir.await @sp_1_0
    %6 = qsrir.is_some @c2
    %7 = qsrir.needs_exec(%6)
    scf.if %7 {
      %11 = qsrir.load @c2 : -> <i64>
      %12 = qsrir.execute @PingPong_Ping_on_receive(%11) : (!qsrir.option<i64>) -> !qsrir.option<i1>
      qsrir.store %12 -> @c1 : !qsrir.option<i1>
    }
    qsrir.signal @sp_1_0
    %9 = qsrir.is_some @c1
    %10 = qsrir.needs_exec(%9)
    scf.if %10 {
      %11 = qsrir.load @c1 : -> <i1>
      qsrir.execute @PingPong_Pong_on_finish(%11) : (!qsrir.option<i1>) -> ()
    }
    qsrir.signal @sp_1_0
    return
  }
}

// CHECK-LABEL: func.func @schedule_0()
// CHECK: %[[SEND0:[a-zA-Z0-9_]+]] = qsrir.execute @PingPong_Ping_do_send()
// CHECK: qsrir.store %[[SEND0]] -> @c0 : !qsrir.option<i64>
// CHECK: qsrir.is_some @c0
// CHECK: %[[IN0:[a-zA-Z0-9_]+]] = qsrir.load @c0 : -> <i64>
// CHECK: %[[PONG0:[a-zA-Z0-9_]+]] = qsrir.execute @PingPong_Pong_on_receive(%[[IN0]])
// CHECK: qsrir.store %[[PONG0]] -> @c2 : !qsrir.option<i64>
// CHECK: qsrir.await @sp_1_0
// CHECK: qsrir.is_some @c2
// CHECK: %[[BACK0:[a-zA-Z0-9_]+]] = qsrir.load @c2 : -> <i64>
// CHECK: %[[FIN0:[a-zA-Z0-9_]+]] = qsrir.execute @PingPong_Ping_on_receive(%[[BACK0]])
// CHECK: qsrir.store %[[FIN0]] -> @c1 : !qsrir.option<i1>
// CHECK: qsrir.signal @sp_1_0
// CHECK: qsrir.is_some @c1
// CHECK: %[[FLAG0:[a-zA-Z0-9_]+]] = qsrir.load @c1 : -> <i1>
// CHECK: qsrir.execute @PingPong_Pong_on_finish(%[[FLAG0]])
// CHECK: qsrir.signal @sp_1_0
// CHECK: return

// CHECK-LABEL: func.func @schedule_1()
// CHECK: %[[SEND1:[a-zA-Z0-9_]+]] = qsrir.execute @PingPong_Ping_do_send()
// CHECK: qsrir.store %[[SEND1]] -> @c0 : !qsrir.option<i64>
// CHECK: qsrir.is_some @c0
// CHECK: %[[IN1:[a-zA-Z0-9_]+]] = qsrir.load @c0 : -> <i64>
// CHECK: %[[PONG1:[a-zA-Z0-9_]+]] = qsrir.execute @PingPong_Pong_on_receive(%[[IN1]])
// CHECK: qsrir.store %[[PONG1]] -> @c2 : !qsrir.option<i64>
// CHECK: qsrir.await @sp_1_0
// CHECK: qsrir.is_some @c2
// CHECK: %[[BACK1:[a-zA-Z0-9_]+]] = qsrir.load @c2 : -> <i64>
// CHECK: %[[FIN1:[a-zA-Z0-9_]+]] = qsrir.execute @PingPong_Ping_on_receive(%[[BACK1]])
// CHECK: qsrir.store %[[FIN1]] -> @c1 : !qsrir.option<i1>
// CHECK: qsrir.signal @sp_1_0
// CHECK: qsrir.is_some @c1
// CHECK: %[[FLAG1:[a-zA-Z0-9_]+]] = qsrir.load @c1 : -> <i1>
// CHECK: qsrir.execute @PingPong_Pong_on_finish(%[[FLAG1]])
// CHECK: qsrir.signal @sp_1_0
// CHECK: return

