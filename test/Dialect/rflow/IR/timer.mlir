// RUN: rflow-opt %s

"rflow.reactor"() ({
^bb0(%offset: i64 loc("offset"), %period: i64 loc("period")):
  %configured_period = rflow.parameter 2000000 : i64 loc("configured_period")
  %zero = arith.constant 0 : i64
  %million = arith.constant 1000000 : i64
  %static = rflow.timer (%zero, %million) {offset_attr = 0 : i64, period_attr = 1000000 : i64} : !rflow.timer loc("static")
  %dynamic_period = rflow.timer (%zero, %period) {offset_attr = 0 : i64, period_attr = 0 : i64} : !rflow.timer loc("dynamic_period")
  %parameter_period = rflow.timer (%zero, %configured_period) {offset_attr = 0 : i64, period_attr = 2000000 : i64} : !rflow.timer loc("parameter_period")
  %dynamic_offset = rflow.timer (%offset, %million) {offset_attr = 0 : i64, period_attr = 1000000 : i64} : !rflow.timer loc("dynamic_offset")
  %dynamic = rflow.timer (%offset, %period) {offset_attr = 0 : i64, period_attr = 0 : i64} : !rflow.timer loc("dynamic")
}) {
  function_type = () -> (),
  input_names = [],
  output_names = [],
  parameter_names = ["offset", "period"],
  parametertypes = [i64, i64],
  sym_name = "Timers"
} : () -> ()
