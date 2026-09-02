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
    %3 = qsrir.get_sync_point @sp_0_0 : !qsrir.sync_point
    "qsrir.await"(%3) : (!qsrir.sync_point) -> ()
    %4 = qsrir.is_some @c2
    %5 = qsrir.needs_exec(%4)
    scf.if %5 {
      %13 = qsrir.load @c2 : -> <i32>
      %14 = qsrir.execute @Filter_process(%13) : (!qsrir.option<i32>) -> !qsrir.option<i32>
      qsrir.store %14 -> @c4 : !qsrir.option<i32>
    }
    %6 = qsrir.get_sync_point @sp_0_0 : !qsrir.sync_point
    "qsrir.signal"(%6) : (!qsrir.sync_point) -> ()
    %c1000_i64 = arith.constant 1000 : i64
    qsrir.delay_until %0, %c1000_i64
    %7 = arith.addi %0, %c1000_i64 : i64
    %8 = qsrir.get_sync_point @sp_1_0 : !qsrir.sync_point
    "qsrir.await"(%8) : (!qsrir.sync_point) -> ()
    %9 = qsrir.is_some @c3
    %10 = qsrir.needs_exec(%9)
    scf.if %10 {
      %13 = qsrir.load @c3 : -> <i32>
      qsrir.execute @Receiver_handle(%13) : (!qsrir.option<i32>) -> ()
    }
    %11 = qsrir.get_sync_point @sp_1_0 : !qsrir.sync_point
    "qsrir.signal"(%11) : (!qsrir.sync_point) -> ()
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
    %1 = qsrir.get_sync_point @sp_0_1 : !qsrir.sync_point
    "qsrir.await"(%1) : (!qsrir.sync_point) -> ()
    %2 = qsrir.is_some @c0
    %3 = qsrir.needs_exec(%2)
    scf.if %3 {
      %15 = qsrir.load @c0 : -> <i32>
      qsrir.execute @Receiver_handle(%15) : (!qsrir.option<i32>) -> ()
    }
    %4 = qsrir.get_sync_point @sp_0_1 : !qsrir.sync_point
    "qsrir.signal"(%4) : (!qsrir.sync_point) -> ()
    %5 = qsrir.get_sync_point @sp_0_1 : !qsrir.sync_point
    "qsrir.await"(%5) : (!qsrir.sync_point) -> ()
    %6 = qsrir.is_some @c1
    %7 = qsrir.needs_exec(%6)
    scf.if %7 {
      %15 = qsrir.load @c1 : -> <i32>
      %16 = qsrir.execute @Filter_process(%15) : (!qsrir.option<i32>) -> !qsrir.option<i32>
      qsrir.store %16 -> @c3 : !qsrir.option<i32>
    }
    %8 = qsrir.get_sync_point @sp_0_1 : !qsrir.sync_point
    "qsrir.signal"(%8) : (!qsrir.sync_point) -> ()
    %c1000_i64 = arith.constant 1000 : i64
    qsrir.delay_until %0, %c1000_i64
    %9 = arith.addi %0, %c1000_i64 : i64
    %10 = qsrir.get_sync_point @sp_0_1 : !qsrir.sync_point
    "qsrir.await"(%10) : (!qsrir.sync_point) -> ()
    %11 = qsrir.is_some @c4
    %12 = qsrir.needs_exec(%11)
    scf.if %12 {
      %15 = qsrir.load @c4 : -> <i32>
      qsrir.execute @Receiver_handle(%15) : (!qsrir.option<i32>) -> ()
    }
    %13 = qsrir.get_sync_point @sp_0_1 : !qsrir.sync_point
    "qsrir.signal"(%13) : (!qsrir.sync_point) -> ()
    %c1000000000_i64 = arith.constant 1000000000 : i64
    qsrir.delay_until %9, %c1000000000_i64
    %14 = arith.addi %9, %c1000000000_i64 : i64
    return
  }
}

