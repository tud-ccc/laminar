// RUN: not rflow-opt %s 2>&1 | FileCheck %s
// CHECK: timer offset cannot be negative, got -1
// CHECK: reactor type '@NonExistent' not found in module

// TEST: TimerOp — negative offset.
"rflow.reactor"() ({
    ^bb0(%in: !rflow.input<i32> loc("in")):
        %offset = arith.constant -1 : i64
        %period = arith.constant 1000000000 : i64
        %t = rflow.timer (%offset, %period) {offset_attr = -1 : i64, period_attr = 1000000000 : i64} : !rflow.timer loc("t")
}) {function_type = (!rflow.input<i32>) -> (), input_names = ["in"], output_names = [], parameter_names = [], parametertypes = [], sym_name = "TestTimerNeg"} : () -> ()

// TEST: DeploymentOp — instantiated reactor type does not exist.
"rflow.deployment"() ({
    ^bb0():
        %bad = rflow.instance @NonExistent() : () -> !rflow.instance loc("bad")
}) {function_type = () -> (), input_names = [], output_names = [], sym_name = "BadDeploy"} : () -> () loc("BadDeploy")
