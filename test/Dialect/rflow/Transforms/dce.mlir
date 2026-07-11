// RUN: rflow-opt --canonicalize %s

// This reactor is never instantiated and has ports -> should be REMOVED
"rflow.reactor"() ({
    ^bb0(%in: !rflow.input<i32> loc("in"), %out: !rflow.output<i32> loc("out")):
        %t = rflow.timer (0, 1000000000) : !rflow.timer loc("t")
        "rflow.reaction"() ({
            ^bb0(%t_t: !rflow.timer, %in_t: !rflow.input<i32>, %out_s: !rflow.output<i32>):
                %v = rflow.load %in_t : !rflow.input<i32> -> i32
                rflow.store %out_s, %v : !rflow.output<i32>, i32
        }) {function_type = (!rflow.timer, !rflow.input<i32>) -> (!rflow.output<i32>), sources = ["t", "in"], observers = [], effects = ["out"], sym_name = "noop"} : () -> ()
}) {function_type = (!rflow.input<i32>) -> (!rflow.output<i32>), input_names = ["in"], output_names = ["out"], sym_name = "Unused"} : () -> ()

// This reactor IS instantiated -> should be KEPT
"rflow.reactor"() ({
    ^bb0(%out: !rflow.output<i32> loc("out")):
        %t = rflow.timer (0, 1000000000) : !rflow.timer loc("t")
        %zero = arith.constant 0 : i32
        %counter = rflow.state %zero : i32 loc("counter")
        %ninety_nine = arith.constant 99 : i32
        %unused = rflow.state %ninety_nine : i32 loc("unused")
        %action = rflow.action logical : !rflow.action loc("action")

        "rflow.reaction"() ({
            ^bb0(%t_s: !rflow.timer, %counter_o: i32, %out_e: !rflow.output<i32>):
                %v   = rflow.load %counter_o : i32 -> i32
                %c   = arith.constant 1 : i32
                %nxt = arith.addi %v, %c : i32
                rflow.store %counter_o, %nxt : i32, i32
                rflow.store %out_e, %nxt : !rflow.output<i32>, i32
        }) {function_type = (!rflow.timer, i32) -> (!rflow.output<i32>), sources = ["t"], observers = ["counter"], effects = ["out"], sym_name = "send"} : () -> ()
}) {function_type = () -> (!rflow.output<i32>), input_names = [], output_names = ["out"], sym_name = "Sender"} : () -> ()

// Top-level main reactor -> always KEPT
"rflow.deployment"() ({
    ^bb0():
        %s = rflow.instance @Sender() loc("s")
}) {function_type = () -> (), input_names = [], output_names = [], sym_name = "Main"} : () -> () loc("Main")
