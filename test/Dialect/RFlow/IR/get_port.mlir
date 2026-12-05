// RUN: rflow-opt %s | FileCheck %s
// RUN: rflow-opt --mlir-print-op-generic --mlir-print-debuginfo %s | rflow-opt

module {
  "rflow.reactor"() ({
  ^bb0(%in: !rflow.input<i32> loc("in"), %out: !rflow.output<i32> loc("out")):
  }) {function_type = (!rflow.input<i32>) -> !rflow.output<i32>, input_names = ["in"], output_names = ["out"], parameter_names = [], parametertypes = [], sym_name = "Nested"} : () -> ()

  "rflow.reactor"() ({
    %nested = rflow.instance @Nested() : () -> !rflow.instance loc("nested")
    %nested_out = rflow.get_port %nested:output(0) {isoutput, port_name = "out"} : (!rflow.instance) -> (!rflow.output<i32>) loc("nested.out")
    %nested_in = rflow.get_port %nested:input(0) {port_name = "in"} : (!rflow.instance) -> (!rflow.input<i32>) loc("nested.in")
  }) {function_type = () -> (), input_names = [], output_names = [], parameter_names = [], parametertypes = [], sym_name = "Host"} : () -> ()
}

// CHECK: %[[NESTED:.*]] = rflow.instance @Nested() : () -> !rflow.instance
// CHECK: rflow.get_port %[[NESTED]]:output(0) {isoutput, port_name = "out"} : (!rflow.instance) -> (!rflow.output<i32>) loc("nested.out")
// CHECK: rflow.get_port %[[NESTED]]:input(0) {port_name = "in"} : (!rflow.instance) -> (!rflow.input<i32>) loc("nested.in")
