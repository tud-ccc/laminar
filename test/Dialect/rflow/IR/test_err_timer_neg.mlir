// TEST: TimerOp — Negative offset
// expect error: timer offset cannot be negative, got -1

rflow.reactor @Test() {
    rflow.timer @t(-1 sec, 1 sec)
}
