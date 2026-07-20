// RUN: rflow-opt %s

"rflow.reactor"() ({
^bb0(%offset: i64 loc("offset"), %period: i64 loc("period")):
  %configured_period = rflow.parameter 2000000 : i64 loc("configured_period")
  %static = rflow.timer (0, 1000000) : !rflow.timer loc("static")
  %dynamic_period = rflow.timer (0, %period) : !rflow.timer loc("dynamic_period")
  %parameter_period = rflow.timer (0, %configured_period) : !rflow.timer loc("parameter_period")
  %dynamic_offset = rflow.timer (%offset, 1000000) : !rflow.timer loc("dynamic_offset")
  %dynamic = rflow.timer (%offset, %period) : !rflow.timer loc("dynamic")
}) {
  function_type = () -> (),
  input_names = [],
  output_names = [],
  parameter_names = ["offset", "period"],
  parametertypes = [i64, i64],
  sym_name = "Timers"
} : () -> ()
