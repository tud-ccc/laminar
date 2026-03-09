// TEST: ReturnOp — wrong number of return values
// expect error: returns 0 values but reaction '@send' expects 1

rflow.reactor @Test() {
    rflow.timer @t(0, 1 sec)
    rflow.reaction @send() -> i32 {
        rflow.return
    } {triggers = [@t]}
}
