//test_timer.mlir

lf.reactor @TestTimers() -> () {
    lf.timer @t1(0, 1 sec)
    lf.timer @t2(0, 1 s)
    lf.timer @t3(0, 1 second)
    lf.timer @t4(100 ms, 500 msec)
    lf.timer @t5(1 minute, 5 minutes)
    lf.timer @t6(0, 1 h)
    lf.timer @t7(0, 1 day)
}