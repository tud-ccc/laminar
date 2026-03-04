// TEST: StartupOp — Duplicate startup
// expect error: has multiple startup triggers (at most one allowed)

lf.reactor @Test() {
    lf.startup @init1
    lf.startup @init2
}
