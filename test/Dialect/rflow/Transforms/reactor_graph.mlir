// RUN: rflow-opt --rflow-reactor-graph %s
//
// Test for ReactorGraphPass - prints reactor instance topology

"rflow.reactor"() ({
    ^bb0(%out: !rflow.output<i32> loc("out")):
        %timer_offset = arith.constant 0 : i64
        %timer_period = arith.constant 1000000000 : i64
        %t = rflow.timer (%timer_offset, %timer_period) : !rflow.timer loc("t")
        "rflow.reaction"(%t, %out) {
            effects = ["out"], observers = [],
            operand_segment_sizes = array<i32: 1, 0, 1>,
            sourceblock = dense<0> : tensor<1xui8>,
            sources = ["t"], sym_name = "send"
        } : (!rflow.timer, !rflow.output<i32>) -> ()
}) {function_type = () -> (!rflow.output<i32>), input_names = [], output_names = ["out"], parameter_names = [], parametertypes = [], sym_name = "Sender"} : () -> ()

"rflow.reactor"() ({
    ^bb0(%in: !rflow.input<i32> loc("in")):
        "rflow.reaction"(%in) {
            effects = [], observers = [],
            operand_segment_sizes = array<i32: 1, 0, 0>,
            sourceblock = dense<0> : tensor<1xui8>,
            sources = ["in"], sym_name = "handle"
        } : (!rflow.input<i32>) -> ()
}) {function_type = (!rflow.input<i32>) -> (), input_names = ["in"], output_names = [], parameter_names = [], parametertypes = [], sym_name = "Receiver"} : () -> ()

"rflow.reactor"() ({
    ^bb0(%in: !rflow.input<i32> loc("in"), %out: !rflow.output<i32> loc("out")):
        %init = rflow.startup : !rflow.startup loc("init")
        "rflow.reaction"(%init) {
            effects = [], observers = [],
            operand_segment_sizes = array<i32: 1, 0, 0>,
            sourceblock = dense<0> : tensor<1xui8>,
            sources = ["init"], sym_name = "on_init"
        } : (!rflow.startup) -> ()
        "rflow.reaction"(%in, %out) {
            effects = ["out"], observers = [],
            operand_segment_sizes = array<i32: 1, 0, 1>,
            sourceblock = dense<0> : tensor<1xui8>,
            sources = ["in"], sym_name = "process"
        } : (!rflow.input<i32>, !rflow.output<i32>) -> ()
}) {function_type = (!rflow.input<i32>) -> (!rflow.output<i32>), input_names = ["in"], output_names = ["out"], parameter_names = [], parametertypes = [], sym_name = "Filter"} : () -> ()

"rflow.deployment"() ({
    ^bb0():
        %s = rflow.instance @Sender() : () -> !rflow.instance loc("s")
        %r = rflow.instance @Receiver() : () -> !rflow.instance loc("r")
        rflow.connect(%s:output(0), %r:input(0))

        %src = rflow.instance @Sender() : () -> !rflow.instance loc("src")
        %f1 = rflow.instance @Filter() : () -> !rflow.instance loc("f1")
        %f2 = rflow.instance @Filter() : () -> !rflow.instance loc("f2")
        %sink1 = rflow.instance @Receiver() : () -> !rflow.instance loc("sink1")
        %sink2 = rflow.instance @Receiver() : () -> !rflow.instance loc("sink2")
        rflow.connect(%src:output(0), %f1:input(0))
        rflow.connect(%f1:output(0), %sink1:input(0)) {after = 1000}
        rflow.connect(%src:output(0), %f2:input(0))
        rflow.connect(%f2:output(0), %sink2:input(0)) {after = 1000}
}) {function_type = () -> (), input_names = [], output_names = [], sym_name = "Main"} : () -> () loc("Main")
