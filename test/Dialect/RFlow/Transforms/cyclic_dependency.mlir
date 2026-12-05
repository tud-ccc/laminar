// RUN: rflow-opt %s
//
// Test that a cyclic instance topology parses with the current IR syntax.
// The ReactorOp cyclic dependency verifier is currently disabled.

"rflow.reactor"() ({
    ^bb0(%in: !rflow.input<i32> loc("in"), %out: !rflow.output<i32> loc("out")):
        "rflow.reaction"(%in, %out) {
            effects = ["out"], observers = [],
            operand_segment_sizes = array<i32: 1, 0, 1>,
            sourceblock = dense<0> : tensor<1xui8>,
            sources = ["in"], sym_name = "forward"
        } : (!rflow.input<i32>, !rflow.output<i32>) -> ()
}) {function_type = (!rflow.input<i32>) -> (!rflow.output<i32>), input_names = ["in"], output_names = ["out"], parameter_names = [], parametertypes = [], sym_name = "A"} : () -> ()

// Cycle: @a -> @b -> @a via symbolic connections.
"rflow.reactor"() ({
    ^bb0():
        %a = rflow.instance @A() : () -> !rflow.instance loc("a")
        %b = rflow.instance @A() : () -> !rflow.instance loc("b")
        rflow.connect(%a:output(0), %b:input(0))
        rflow.connect(%b:output(0), %a:input(0))
}) {function_type = () -> (), input_names = [], output_names = [], parameter_names = [], parametertypes = [], sym_name = "CyclicMain"} : () -> ()
