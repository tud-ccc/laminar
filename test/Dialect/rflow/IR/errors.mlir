// RUN: rflow-opt --verify-diagnostics %s

// TEST: TimerOp — negative offset.
"rflow.reactor"() ({
    ^bb0(%in: !rflow.input<i32> loc("in")):
        %t = rflow.timer (-1, 1000000000) : !rflow.timer loc("t"("/home/bo2td/workspace/rflow-mlir/test/Dialect/rflow/IR/errors.mlir":6:14)) // expected-error {{timer offset cannot be negative}}
}) {function_type = (!rflow.input<i32>) -> (), input_names = ["in"], output_names = [], parameter_names = [], parametertypes = [], sym_name = "TestTimerNeg"} : () -> ()

// TEST: DeploymentOp — instantiated reactor type does not exist.
"rflow.deployment"() ({
    ^bb0():
        %bad = rflow.instance @NonExistent() : () -> !rflow.instance loc("bad"("/home/bo2td/workspace/rflow-mlir/test/Dialect/rflow/IR/errors.mlir":12:16)) // expected-error {{reactor type '@NonExistent' not found in module}}
}) {function_type = () -> (), input_names = [], output_names = [], sym_name = "BadDeploy"} : () -> () loc("BadDeploy")
