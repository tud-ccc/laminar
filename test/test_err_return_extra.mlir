// TEST: ReturnOp — redundant return value
// expect error: returns 1 values but reaction '@handle' expects 0

lf.reactor @Test() {
    lf.timer @t(0, 1 sec)
    lf.reaction @handle() {
        %c = arith.constant 42 : i32
        lf.return %c : i32
    } {triggers = [@t]}
}
