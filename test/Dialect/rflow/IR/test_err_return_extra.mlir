// RUN: rflow-opt --verify-diagnostics %s
// TEST: ReturnOp — redundant return value

rflow.reactor @Test() {
    rflow.trigger @t timer (0, 1 sec)
    rflow.reaction @handle() {
        %c = arith.constant 42 : i32
         // expected-error @below {{returns 1 values but reaction '@handle' expects 0 return values}}
        rflow.return %c : i32
    } {triggers = [@t]}
}
