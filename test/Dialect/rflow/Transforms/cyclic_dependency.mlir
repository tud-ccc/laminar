// RUN: rflow-opt %s
//
// Test that a cyclic instance topology parses with the current IR syntax.
// The ReactorOp cyclic dependency verifier is currently disabled.

"rflow.reactor"() ({
    ^bb0(%in: !rflow.input<i32> loc("in"), %out: !rflow.output<i32> loc("out")):
        "rflow.reaction"() ({
            ^bb0(%in_s: !rflow.input<i32>, %out_e: !rflow.output<i32>):
                %v = rflow.load %in_s : !rflow.input<i32> -> i32
                rflow.store %out_e, %v : !rflow.output<i32>, i32
        }) {function_type = (!rflow.input<i32>) -> (!rflow.output<i32>), sources = ["in"], observers = [], effects = ["out"], sym_name = "forward"} : () -> ()
}) {function_type = (!rflow.input<i32>) -> (!rflow.output<i32>), input_names = ["in"], output_names = ["out"], sym_name = "A"} : () -> ()

// Cycle: @a -> @b -> @a via symbolic connections.
"rflow.reactor"() ({
    ^bb0():
        %a = rflow.instance @A() loc("a")
        %b = rflow.instance @A() loc("b")
        rflow.connect(%a:output(0), %b:input(0))
        rflow.connect(%b:output(0), %a:input(0))
}) {function_type = () -> (), input_names = [], output_names = [], sym_name = "CyclicMain"} : () -> ()
