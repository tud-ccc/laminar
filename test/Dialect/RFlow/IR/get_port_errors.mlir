// RUN: not rflow-opt %s 2>&1 | FileCheck %s

// CHECK: output port index 1 out of bounds for reactor '@Nested' which has 1 output port(s)
// CHECK: port_name 'wrong' does not match output port 0 of reactor '@Nested', expected 'out'
// CHECK: result type '!rflow.output<i64>' does not match output port 'out' type '!rflow.output<i32>'
// CHECK: location name 'nested.wrong' does not match expected port name 'nested.out'

module {
  "rflow.reactor"() ({
  ^bb0(%in: !rflow.input<i32> loc("in"), %out: !rflow.output<i32> loc("out")):
  }) {function_type = (!rflow.input<i32>) -> !rflow.output<i32>, input_names = ["in"], output_names = ["out"], parameter_names = [], parametertypes = [], sym_name = "Nested"} : () -> ()

  "rflow.reactor"() ({
    %nested = rflow.instance @Nested() : () -> !rflow.instance loc("nested")
    %port = rflow.get_port %nested:output(1) {isoutput, port_name = "out"} : (!rflow.instance) -> (!rflow.output<i32>) loc("nested.out")
  }) {function_type = () -> (), input_names = [], output_names = [], parameter_names = [], parametertypes = [], sym_name = "BadIndex"} : () -> ()

  "rflow.reactor"() ({
    %nested = rflow.instance @Nested() : () -> !rflow.instance loc("nested")
    %port = rflow.get_port %nested:output(0) {isoutput, port_name = "wrong"} : (!rflow.instance) -> (!rflow.output<i32>) loc("nested.wrong")
  }) {function_type = () -> (), input_names = [], output_names = [], parameter_names = [], parametertypes = [], sym_name = "BadName"} : () -> ()

  "rflow.reactor"() ({
    %nested = rflow.instance @Nested() : () -> !rflow.instance loc("nested")
    %port = rflow.get_port %nested:output(0) {isoutput, port_name = "out"} : (!rflow.instance) -> (!rflow.output<i64>) loc("nested.out")
  }) {function_type = () -> (), input_names = [], output_names = [], parameter_names = [], parametertypes = [], sym_name = "BadType"} : () -> ()

  "rflow.reactor"() ({
    %nested = rflow.instance @Nested() : () -> !rflow.instance loc("nested")
    %port = rflow.get_port %nested:output(0) {isoutput, port_name = "out"} : (!rflow.instance) -> (!rflow.output<i32>) loc("nested.wrong")
  }) {function_type = () -> (), input_names = [], output_names = [], parameter_names = [], parametertypes = [], sym_name = "BadLocation"} : () -> ()
}
