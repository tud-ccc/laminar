// RUN: rflow-opt --verify-diagnostics %s
// TEST: ReturnOp — Return type mismatch

rflow.reactor @Test() {
    rflow.trigger @t timer (0, 1 sec)
    rflow.reaction @send() -> i32 {
        %c = arith.constant 3.14 : f32
          // expected-error @below {{return value #0 type mismatch: got 'f32' but reaction '@send' expects 'i32'}}
        rflow.return %c : f32
    } {triggers = [@t]}
}
