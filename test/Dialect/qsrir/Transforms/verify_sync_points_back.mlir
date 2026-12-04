// RUN: rflow-opt --verify-sync-points %s 2>&1 | FileCheck %s
//
// Backward sync points are pre-seeded with one signal during init so the first
// periodic iteration is not stalled waiting for a previous iteration.  They
// legitimately have signals == awaits + 1; the VERIFY pass must accept this.
// A normal (non-back) sync point still requires exact balance.

module {
  // Backward sync: seeded once in init_0, signalled once in periodic_0, awaited once in periodic_0.
  // Expected: signals=2, awaits=1 -> OK (not IMBALANCE).
  qsrir.sync_point @sp_periodic_e0_back

  // Normal forward sync: signalled once, awaited once -> OK.
  qsrir.sync_point @sp_periodic_e1

  func.func @init_0() {
    qsrir.signal @sp_periodic_e0_back   // seed
    return
  }

  func.func @periodic_0() {
    qsrir.await  @sp_periodic_e0_back   // loop-start await
    qsrir.signal @sp_periodic_e0_back   // loop-end signal
    qsrir.signal @sp_periodic_e1
    return
  }

  func.func @periodic_1() {
    qsrir.await  @sp_periodic_e1
    return
  }
}

// CHECK: [VERIFY] OK        sync_point=sp_periodic_e0_back signals=2 awaits=1
// CHECK: [VERIFY] OK        sync_point=sp_periodic_e1 signals=1 awaits=1
// CHECK: [VERIFY] All sync points balanced.
