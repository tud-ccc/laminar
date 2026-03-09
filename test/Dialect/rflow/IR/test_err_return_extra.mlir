// TEST: ReturnOp — redundant return value
// expect error: returns 1 values but reaction '@handle' expects 0

rflow.reactor @Test() {
    rflow.timer @t(0, 1 sec)
    rflow.reaction @handle() {
        %c = arith.constant 42 : i32
        rflow.return %c : i32
    } {triggers = [@t]}
}
