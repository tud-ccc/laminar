// RUN: rflow-opt --rflow-reactor-graph %s
//
// Test for ReactorGraphPass - prints reactor instance topology

"rflow.reactor"() ({
    ^bb0(%out: !rflow.output<i32> loc("out")):
        %t = rflow.timer (0, 1 sec) : !rflow.timer loc("t")
        "rflow.reaction"() ({
            ^bb0(%t_t: !rflow.timer, %out_s: !rflow.output<i32>):
                %c = arith.constant 42 : i32
                rflow.store %out_s, %c : !rflow.output<i32>, i32
        }) {function_type = (!rflow.timer) -> (!rflow.output<i32>), triggers = ["t"], observes = [], sources = ["out"], sym_name = "send"} : () -> ()
}) {function_type = () -> (!rflow.output<i32>), input_names = [], output_names = ["out"], sym_name = "Sender"} : () -> ()

"rflow.reactor"() ({
    ^bb0(%in: !rflow.input<i32> loc("in")):
        "rflow.reaction"() ({
            ^bb0(%in_t: !rflow.input<i32>):
                %v = rflow.load %in_t : !rflow.input<i32> -> i32
        }) {function_type = (!rflow.input<i32>) -> (), triggers = ["in"], observes = [], sources = [], sym_name = "handle"} : () -> ()
}) {function_type = (!rflow.input<i32>) -> (), input_names = ["in"], output_names = [], sym_name = "Receiver"} : () -> ()

"rflow.reactor"() ({
    ^bb0(%in: !rflow.input<i32> loc("in"), %out: !rflow.output<i32> loc("out")):
        "rflow.reaction"() ({
            ^bb0(%in_t: !rflow.input<i32>, %out_s: !rflow.output<i32>):
                %v = rflow.load %in_t : !rflow.input<i32> -> i32
                rflow.store %out_s, %v : !rflow.output<i32>, i32
        }) {function_type = (!rflow.input<i32>) -> (!rflow.output<i32>), triggers = ["in"], observes = [], sources = ["out"], sym_name = "process"} : () -> ()
}) {function_type = (!rflow.input<i32>) -> (!rflow.output<i32>), input_names = ["in"], output_names = ["out"], sym_name = "Filter"} : () -> ()

"rflow.deployment"() ({
    ^bb0():
        rflow.instance @Sender as @s
        rflow.instance @Receiver as @r
        rflow.connect @s output(0) -> @r input(0) : i32

        rflow.instance @Sender as @src
        rflow.instance @Filter as @f1
        rflow.instance @Filter as @f2
        rflow.instance @Receiver as @sink1
        rflow.instance @Receiver as @sink2
        rflow.connect @src output(0) -> @f1 input(0) : i32
        rflow.connect @f1 output(0) -> @sink1 input(0) : i32
        rflow.connect @src output(0) -> @f2 input(0) : i32
        rflow.connect @f2 output(0) -> @sink2 input(0) : i32
}) {function_type = () -> (), input_names = [], output_names = [], sym_name = "Main"} : () -> () loc("Main")
