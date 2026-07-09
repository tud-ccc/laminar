// RUN: rflow-opt --verify-diagnostics %s
//
// Test that ConnectOp parses correctly even with mismatched port types.
// Type checking is not enforced at the dialect level currently.

"rflow.reactor"() ({
    ^bb0(%out: !rflow.output<i32> loc("out")):
        %t = rflow.timer (0, 1000000000) : !rflow.timer loc("t")
        "rflow.reaction"() ({
            ^bb0(%t_t: !rflow.timer, %out_s: !rflow.output<i32>):
                %c = arith.constant 42 : i32
                rflow.store %out_s, %c : !rflow.output<i32>, i32
        }) {function_type = (!rflow.timer) -> (!rflow.output<i32>), triggers = ["t"], observes = [], sources = ["out"], sym_name = "send"} : () -> ()
}) {function_type = () -> (!rflow.output<i32>), input_names = [], output_names = ["out"], sym_name = "IntProducer"} : () -> ()

"rflow.reactor"() ({
    ^bb0(%in: !rflow.input<f64> loc("in")):
        "rflow.reaction"() ({
            ^bb0(%in_t: !rflow.input<f64>):
                %v = rflow.load %in_t : !rflow.input<f64> -> f64
        }) {function_type = (!rflow.input<f64>) -> (), triggers = ["in"], observes = [], sources = [], sym_name = "handle"} : () -> ()
}) {function_type = (!rflow.input<f64>) -> (), input_names = ["in"], output_names = [], sym_name = "FloatConsumer"} : () -> ()

"rflow.deployment"() ({
    ^bb0():
        %p = rflow.instance @IntProducer() loc("p")
        %c = rflow.instance @FloatConsumer() loc("c")
        // expected-error @below {{port type mismatch}}
        rflow.connect(%p:output(0), %c:input(0))
}) {function_type = () -> (), input_names = [], output_names = [], sym_name = "BadMain"} : () -> () loc("BadMain")
