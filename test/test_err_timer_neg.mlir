// TEST: TimerOp — Negative offset
// expect error: timer offset cannot be negative, got -1

lf.reactor @Test() {
    lf.timer @t(-1 sec, 1 sec)
}
