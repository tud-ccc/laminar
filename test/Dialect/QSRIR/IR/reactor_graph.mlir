// RUN: rflow-opt %s -o /dev/null
// RUN: rflow-opt %s -o %t
// RUN: FileCheck %s < %t
// RUN: rflow-opt %t -o %t.roundtrip
// RUN: FileCheck %s < %t.roundtrip
//
// Verify symbol-based container access and synchronization, including round-trip.
// Reaction bodies are placeholders; this is not an executable benchmark.

module {
  func.func @Sender_send() -> !qsrir.option<i32> {
    %0 = qsrir.none : <i32>
    return %0 : !qsrir.option<i32>
  }
  func.func @Receiver_handle(%arg0: !qsrir.option<i32>) {
    return
  }
  func.func @Filter_process(%arg0: !qsrir.option<i32>) -> !qsrir.option<i32> {
    %0 = qsrir.none : <i32>
    return %0 : !qsrir.option<i32>
  }
  qsrir.sync_point @sp_0_0
  qsrir.sync_point @sp_0_1
  qsrir.sync_point @sp_1_0
  qsrir.sync_point @sp_1_1
  qsrir.container @c0 : i32
  qsrir.container @c1 : i32
  qsrir.container @c2 : i32
  qsrir.container @c3 : i32
  qsrir.container @c4 : i32
  func.func @schedule_0() {
    %c0_i64 = arith.constant 0 : i64
    %c0_i64_0 = arith.constant 0 : i64
    qsrir.delay_until %c0_i64, %c0_i64_0
    %0 = arith.addi %c0_i64, %c0_i64_0 : i64
    %true = arith.constant true
    %1 = qsrir.needs_exec(%true)
    scf.if %1 {
      %13 = qsrir.execute @Sender_send() : () -> !qsrir.option<i32>
      qsrir.store %13 -> @c0 : !qsrir.option<i32>
    }
    %true_1 = arith.constant true
    %2 = qsrir.needs_exec(%true_1)
    scf.if %2 {
      %13 = qsrir.execute @Sender_send() : () -> !qsrir.option<i32>
      qsrir.store %13 -> @c1 : !qsrir.option<i32>
    }
    qsrir.await @sp_0_0
    %4 = qsrir.is_some @c2
    %5 = qsrir.needs_exec(%4)
    scf.if %5 {
      %13 = qsrir.load @c2 : -> <i32>
      %14 = qsrir.execute @Filter_process(%13) : (!qsrir.option<i32>) -> !qsrir.option<i32>
      qsrir.store %14 -> @c4 : !qsrir.option<i32>
    }
    qsrir.signal @sp_0_0
    %c1000_i64 = arith.constant 1000 : i64
    qsrir.delay_until %0, %c1000_i64
    %7 = arith.addi %0, %c1000_i64 : i64
    qsrir.await @sp_1_0
    %9 = qsrir.is_some @c3
    %10 = qsrir.needs_exec(%9)
    scf.if %10 {
      %13 = qsrir.load @c3 : -> <i32>
      qsrir.execute @Receiver_handle(%13) : (!qsrir.option<i32>) -> ()
    }
    qsrir.signal @sp_1_0
    %c1000000000_i64 = arith.constant 1000000000 : i64
    qsrir.delay_until %7, %c1000000000_i64
    %12 = arith.addi %7, %c1000000000_i64 : i64
    return
  }
  func.func @schedule_1() {
    %c0_i64 = arith.constant 0 : i64
    %c0_i64_0 = arith.constant 0 : i64
    qsrir.delay_until %c0_i64, %c0_i64_0
    %0 = arith.addi %c0_i64, %c0_i64_0 : i64
    qsrir.await @sp_0_1
    %2 = qsrir.is_some @c0
    %3 = qsrir.needs_exec(%2)
    scf.if %3 {
      %15 = qsrir.load @c0 : -> <i32>
      qsrir.execute @Receiver_handle(%15) : (!qsrir.option<i32>) -> ()
    }
    qsrir.signal @sp_0_1
    qsrir.await @sp_0_1
    %6 = qsrir.is_some @c1
    %7 = qsrir.needs_exec(%6)
    scf.if %7 {
      %15 = qsrir.load @c1 : -> <i32>
      %16 = qsrir.execute @Filter_process(%15) : (!qsrir.option<i32>) -> !qsrir.option<i32>
      qsrir.store %16 -> @c3 : !qsrir.option<i32>
    }
    qsrir.signal @sp_0_1
    %c1000_i64 = arith.constant 1000 : i64
    qsrir.delay_until %0, %c1000_i64
    %9 = arith.addi %0, %c1000_i64 : i64
    qsrir.await @sp_0_1
    %11 = qsrir.is_some @c4
    %12 = qsrir.needs_exec(%11)
    scf.if %12 {
      %15 = qsrir.load @c4 : -> <i32>
      qsrir.execute @Receiver_handle(%15) : (!qsrir.option<i32>) -> ()
    }
    qsrir.signal @sp_0_1
    %c1000000000_i64 = arith.constant 1000000000 : i64
    qsrir.delay_until %9, %c1000000000_i64
    %14 = arith.addi %9, %c1000000000_i64 : i64
    return
  }
}

// CHECK-LABEL: func.func @schedule_0()
// CHECK: qsrir.delay_until
// CHECK: qsrir.await @sp_0_0
// CHECK: qsrir.load @c2 : -> <i32>
// CHECK: qsrir.execute @Filter_process(
// CHECK: qsrir.signal @sp_0_0
// CHECK: %[[DELAY0:[a-zA-Z0-9_]+]] = arith.constant 1000 : i64
// CHECK: qsrir.delay_until {{%[a-zA-Z0-9_]+}}, %[[DELAY0]]
// CHECK: qsrir.await @sp_1_0
// CHECK: qsrir.load @c3 : -> <i32>
// CHECK: qsrir.execute @Receiver_handle(
// CHECK: qsrir.signal @sp_1_0
// CHECK: %[[PERIOD0:[a-zA-Z0-9_]+]] = arith.constant 1000000000 : i64
// CHECK: qsrir.delay_until {{%[a-zA-Z0-9_]+}}, %[[PERIOD0]]
// CHECK: return

// CHECK-LABEL: func.func @schedule_1()
// CHECK: qsrir.delay_until
// CHECK: qsrir.await @sp_0_1
// CHECK: qsrir.load @c0 : -> <i32>
// CHECK: qsrir.execute @Receiver_handle(
// CHECK: qsrir.signal @sp_0_1
// CHECK: qsrir.await @sp_0_1
// CHECK: qsrir.load @c1 : -> <i32>
// CHECK: qsrir.execute @Filter_process(
// CHECK: qsrir.store {{%[a-zA-Z0-9_]+}} -> @c3 : !qsrir.option<i32>
// CHECK: qsrir.signal @sp_0_1
// CHECK: %[[DELAY1:[a-zA-Z0-9_]+]] = arith.constant 1000 : i64
// CHECK: qsrir.delay_until {{%[a-zA-Z0-9_]+}}, %[[DELAY1]]
// CHECK: qsrir.await @sp_0_1
// CHECK: qsrir.load @c4 : -> <i32>
// CHECK: qsrir.execute @Receiver_handle(
// CHECK: qsrir.signal @sp_0_1
// CHECK: %[[PERIOD1:[a-zA-Z0-9_]+]] = arith.constant 1000000000 : i64
// CHECK: qsrir.delay_until {{%[a-zA-Z0-9_]+}}, %[[PERIOD1]]
// CHECK: return

