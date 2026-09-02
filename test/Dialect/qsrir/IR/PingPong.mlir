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
      %12 = qsrir.get_container @c0 : <i64>
      qsrir.store %11 -> %12 : <i64>, <i64>
    }
    %1 = qsrir.get_container @c0 : <i64>
    %2 = qsrir.is_some %1 : <i64>
    %3 = qsrir.needs_exec(%2)
    scf.if %3 {
      %11 = qsrir.load %1 : <i64> -> <i64>
      %12 = qsrir.execute @PingPong_Pong_on_receive(%11) : (!qsrir.option<i64>) -> !qsrir.option<i64>
      %13 = qsrir.get_container @c2 : <i64>
      qsrir.store %12 -> %13 : <i64>, <i64>
    }
    %4 = qsrir.get_sync_point @sp_1_0 : !qsrir.sync_point
    "qsrir.await"(%4) : (!qsrir.sync_point) -> ()
    %5 = qsrir.get_container @c2 : <i64>
    %6 = qsrir.is_some %5 : <i64>
    %7 = qsrir.needs_exec(%6)
    scf.if %7 {
      %11 = qsrir.load %5 : <i64> -> <i64>
      %12 = qsrir.execute @PingPong_Ping_on_receive(%11) : (!qsrir.option<i64>) -> !qsrir.option<i1>
      %13 = qsrir.get_container @c1 : <i1>
      qsrir.store %12 -> %13 : <i1>, <i1>
    }
    "qsrir.signal"(%4) : (!qsrir.sync_point) -> ()
    %8 = qsrir.get_container @c1 : <i1>
    %9 = qsrir.is_some %8 : <i1>
    %10 = qsrir.needs_exec(%9)
    scf.if %10 {
      %11 = qsrir.load %8 : <i1> -> <i1>
      qsrir.execute @PingPong_Pong_on_finish(%11) : (!qsrir.option<i1>) -> ()
    }
    "qsrir.signal"(%4) : (!qsrir.sync_point) -> ()
    return
  }
  func.func @schedule_1() {
    %0 = qsrir.needs_exec()
    scf.if %0 {
      %11 = qsrir.execute @PingPong_Ping_do_send() : () -> !qsrir.option<i64>
      %12 = qsrir.get_container @c0 : <i64>
      qsrir.store %11 -> %12 : <i64>, <i64>
    }
    %1 = qsrir.get_container @c0 : <i64>
    %2 = qsrir.is_some %1 : <i64>
    %3 = qsrir.needs_exec(%2)
    scf.if %3 {
      %11 = qsrir.load %1 : <i64> -> <i64>
      %12 = qsrir.execute @PingPong_Pong_on_receive(%11) : (!qsrir.option<i64>) -> !qsrir.option<i64>
      %13 = qsrir.get_container @c2 : <i64>
      qsrir.store %12 -> %13 : <i64>, <i64>
    }
    %4 = qsrir.get_sync_point @sp_1_0 : !qsrir.sync_point
    "qsrir.await"(%4) : (!qsrir.sync_point) -> ()
    %5 = qsrir.get_container @c2 : <i64>
    %6 = qsrir.is_some %5 : <i64>
    %7 = qsrir.needs_exec(%6)
    scf.if %7 {
      %11 = qsrir.load %5 : <i64> -> <i64>
      %12 = qsrir.execute @PingPong_Ping_on_receive(%11) : (!qsrir.option<i64>) -> !qsrir.option<i1>
      %13 = qsrir.get_container @c1 : <i1>
      qsrir.store %12 -> %13 : <i1>, <i1>
    }
    "qsrir.signal"(%4) : (!qsrir.sync_point) -> ()
    %8 = qsrir.get_container @c1 : <i1>
    %9 = qsrir.is_some %8 : <i1>
    %10 = qsrir.needs_exec(%9)
    scf.if %10 {
      %11 = qsrir.load %8 : <i1> -> <i1>
      qsrir.execute @PingPong_Pong_on_finish(%11) : (!qsrir.option<i1>) -> ()
    }
    "qsrir.signal"(%4) : (!qsrir.sync_point) -> ()
    return
  }
}

