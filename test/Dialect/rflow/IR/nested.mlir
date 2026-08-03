module {
  "rflow.reactor"() ({
  ^bb0(%arg1: !rflow.output<none> loc("out")):
  }) {function_type = () -> (!rflow.output<none>), input_names = [], output_names = ["out"], parameter_names = [], parametertypes = [], sym_name = "Nested"} : () -> () loc("Nested")
  
  "rflow.reactor"() ({
  ^bb0():
    %0 = rflow.instance @Nested() : () -> !rflow.instance loc("nested")
    //input sample => %arg0 = rflow.get_port %0.input(1) : (!rflow.instance) -> (!rflow.input<none>) loc("nested.tester") {port_name="tester"}
    %arg1 = rflow.get_port %0.output(0) : (!rflow.instance) -> (!rflow.output<none>) loc("nested.out") {isoutput, port_name="out"}
    "rflow.reaction"(%arg1) {effects = [], observers = [], sources = ["nested.out"]} : (!rflow.output<none>) -> () loc(#loc)
  }) {function_type = () -> (), input_names = [], output_names = [], parameter_names = [], parametertypes = [], sym_name = "Host"} : () -> () loc(#loc)
} loc(#loc)
