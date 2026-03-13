// RUN: rflow-opt --verify-diagnostics %s
// TEST: ReturnOp — wrong number of return values

rflow.reactor @Test() {
    rflow.trigger @t timer (0, 1 sec)
    rflow.reaction @send() -> i32 {
        // expected-error @below {{returns 0 values but reaction '@send' expects 1 return values}}
        rflow.return
    } {triggers = [@t]}
}
