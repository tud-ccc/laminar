// RUN: rflow-opt --canonicalize %s

// This reactor is never instantiated and has ports -> should be REMOVED
"rflow.reactor"() ({
    ^bb0(%in: !rflow.input<i32> loc("in"), %out: !rflow.output<i32> loc("out")):
        %timer_offset = arith.constant 0 : i64
        %timer_period = arith.constant 1000000000 : i64
        %t = rflow.timer (%timer_offset, %timer_period) {offset_attr = 0 : i64, period_attr = 1000000000 : i64} : !rflow.timer loc("t")
        "rflow.reaction"(%t, %in, %out) {
            effects = ["out"], observers = [],
            operand_segment_sizes = array<i32: 2, 0, 1>,
            sourceblock = dense<0> : tensor<1xui8>,
            sources = ["t", "in"], sym_name = "noop"
        } : (!rflow.timer, !rflow.input<i32>, !rflow.output<i32>) -> ()
}) {function_type = (!rflow.input<i32>) -> (!rflow.output<i32>), input_names = ["in"], output_names = ["out"], parameter_names = [], parametertypes = [], sym_name = "Unused"} : () -> ()

// This reactor IS instantiated -> should be KEPT
"rflow.reactor"() ({
    ^bb0(%out: !rflow.output<i32> loc("out")):
        %timer_offset = arith.constant 0 : i64
        %timer_period = arith.constant 1000000000 : i64
        %t = rflow.timer (%timer_offset, %timer_period) {offset_attr = 0 : i64, period_attr = 1000000000 : i64} : !rflow.timer loc("t")
        %zero = arith.constant 0 : i32
        %counter = rflow.state %zero : i32 loc("counter")
        %ninety_nine = arith.constant 99 : i32
        %unused = rflow.state %ninety_nine : i32 loc("unused")
        %action = rflow.action logical : !rflow.action loc("action")

        "rflow.reaction"(%t, %counter, %out) {
            effects = ["out"], observers = ["counter"],
            operand_segment_sizes = array<i32: 1, 1, 1>,
            sourceblock = dense<0> : tensor<1xui8>,
            sources = ["t"], sym_name = "send"
        } : (!rflow.timer, i32, !rflow.output<i32>) -> ()
}) {function_type = () -> (!rflow.output<i32>), input_names = [], output_names = ["out"], parameter_names = [], parametertypes = [], sym_name = "Sender"} : () -> ()

// Top-level main reactor -> always KEPT
"rflow.deployment"() ({
    ^bb0():
        %s = rflow.instance @Sender() : () -> !rflow.instance loc("s")
}) {function_type = () -> (), input_names = [], output_names = [], sym_name = "Main"} : () -> () loc("Main")
