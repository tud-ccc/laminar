// RUN: rflow-opt %s | FileCheck %s

module {
  "rflow.reactor"() ({
  ^bb0:
    %startup = rflow.startup : !rflow.startup
    %shutdown = rflow.shutdown : !rflow.shutdown
  }) {
    function_type = () -> (),
    input_names = [],
    output_names = [],
    parameter_names = [],
    parametertypes = [],
    sym_name = "Lifecycle"
  } : () -> ()
}

// CHECK: %[[STARTUP:.*]] = rflow.startup : !rflow.startup
// CHECK: %[[SHUTDOWN:.*]] = rflow.shutdown : !rflow.shutdown
