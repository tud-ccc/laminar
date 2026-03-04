// TEST: ReturnOp — Return type mismatch
// expect error: return value #0 type mismatch: got f32 ... expects i32

lf.reactor @Test() {
    lf.timer @t(0, 1 sec)
    lf.reaction @send() -> i32 {
        %c = arith.constant 3.14 : f32
        lf.return %c : f32
    } {triggers = [@t]}
}
