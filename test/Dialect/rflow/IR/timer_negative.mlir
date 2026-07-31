// RUN: not rflow-opt %s 2>&1 | FileCheck %s
// CHECK: timer period cannot be negative, got -1

"rflow.reactor"() ({
^bb0():
  %zero = arith.constant 0 : i64
  %negative = arith.constant -1 : i64
  %timer = rflow.timer (%zero, %negative) {offset_attr = 0 : i64, period_attr = 0 : i64} : !rflow.timer loc("timer")
}) {
  function_type = () -> (),
  input_names = [],
  output_names = [],
  parameter_names = [],
  parametertypes = [],
  sym_name = "NegativeTimer"
} : () -> ()
