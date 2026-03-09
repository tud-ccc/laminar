// TEST: StartupOp — Duplicate startup
// expect error: has multiple startup triggers (at most one allowed)

rflow.reactor @Test() {
    rflow.startup @init1
    rflow.startup @init2
}
