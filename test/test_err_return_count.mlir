// TEST: ReturnOp — wrong number of return values
// expect error: returns 0 values but reaction '@send' expects 1

lf.reactor @Test() {
    lf.timer @t(0, 1 sec)
    lf.reaction @send() -> i32 {
        lf.return
    } {triggers = [@t]}
}
