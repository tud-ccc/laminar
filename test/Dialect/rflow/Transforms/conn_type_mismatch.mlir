// RUN: rflow-opt --verify-diagnostics %s
//
// Test that ConnectOp rejects mismatched source and destination port types.

"rflow.reactor"() ({
    ^bb0(%out: !rflow.output<i32> loc("out")):
        %timer_offset = arith.constant 0 : i64
        %timer_period = arith.constant 1000000000 : i64
        %t = rflow.timer (%timer_offset, %timer_period) {offset_attr = 0 : i64, period_attr = 1000000000 : i64} : !rflow.timer loc("t")
        "rflow.reaction"(%t, %out) {
            effects = ["out"], observers = [],
            operand_segment_sizes = array<i32: 1, 0, 1>,
            sourceblock = dense<0> : tensor<1xui8>,
            sources = ["t"], sym_name = "send"
        } : (!rflow.timer, !rflow.output<i32>) -> ()
}) {function_type = () -> (!rflow.output<i32>), input_names = [], output_names = ["out"], parameter_names = [], parametertypes = [], sym_name = "IntProducer"} : () -> ()

"rflow.reactor"() ({
    ^bb0(%in: !rflow.input<f64> loc("in")):
        "rflow.reaction"(%in) {
            effects = [], observers = [],
            operand_segment_sizes = array<i32: 1, 0, 0>,
            sourceblock = dense<0> : tensor<1xui8>,
            sources = ["in"], sym_name = "handle"
        } : (!rflow.input<f64>) -> ()
}) {function_type = (!rflow.input<f64>) -> (), input_names = ["in"], output_names = [], parameter_names = [], parametertypes = [], sym_name = "FloatConsumer"} : () -> ()

"rflow.deployment"() ({
    ^bb0():
        %p = rflow.instance @IntProducer() : () -> !rflow.instance loc("p")
        %c = rflow.instance @FloatConsumer() : () -> !rflow.instance loc("c")
        // expected-error @below {{port type mismatch}}
        rflow.connect(%p:output(0), %c:input(0))
}) {function_type = () -> (), input_names = [], output_names = [], sym_name = "BadMain"} : () -> () loc("BadMain")
