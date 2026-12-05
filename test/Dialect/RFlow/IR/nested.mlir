// RUN: rflow-opt %s -o /dev/null
// RUN: rflow-opt --mlir-print-op-generic --mlir-print-debuginfo %s -o %t
// RUN: FileCheck %s < %t
// RUN: rflow-opt --mlir-print-op-generic --mlir-print-debuginfo %t -o %t.roundtrip
// RUN: FileCheck %s < %t.roundtrip
//
// A host reaction uses a nested reactor's output as its source.
// The sourceblock is a placeholder; this test checks IR structure, not execution.

module {
  "rflow.reactor"() ({
  ^bb0(%arg1: !rflow.output<none> loc("out")):
  }) {function_type = () -> (!rflow.output<none>), input_names = [], output_names = ["out"], parameter_names = [], parametertypes = [], sym_name = "Nested"} : () -> () loc("Nested")

  "rflow.reactor"() ({
  ^bb0():
    %0 = rflow.instance @Nested() : () -> !rflow.instance loc("nested")
    %arg1 = rflow.get_port %0:output(0) {isoutput, port_name = "out"} : (!rflow.instance) -> (!rflow.output<none>) loc("nested.out")
    "rflow.reaction"(%arg1) {
      effects = [], observers = [],
      operand_segment_sizes = array<i32: 1, 0, 0>,
      sourceblock = dense<0> : tensor<1xui8>,
      sources = ["nested.out"]
    } : (!rflow.output<none>) -> ()
  }) {function_type = () -> (), input_names = [], output_names = [], parameter_names = [], parametertypes = [], sym_name = "Host"} : () -> () loc("Host")
}

// CHECK: sym_name = "Nested"
// CHECK: sym_name = "Host"
// CHECK: %[[INSTANCE:[a-zA-Z0-9_]+]] = "rflow.instance"()
// CHECK-SAME: reactor_type = @Nested
// CHECK: %[[PORT:[a-zA-Z0-9_]+]] = "rflow.get_port"(%[[INSTANCE]])
// CHECK-SAME: isoutput
// CHECK-SAME: port = 0 : i64
// CHECK-SAME: port_name = "out"
// CHECK-SAME: : (!rflow.instance) -> !rflow.output<none>
// CHECK-SAME: loc(#[[PORTLOC:loc[0-9]+]])
// CHECK: "rflow.reaction"(%[[PORT]])
// CHECK-SAME: effects = []
// CHECK-SAME: observers = []
// CHECK-SAME: operandSegmentSizes = array<i32: 1, 0, 0>
// CHECK-SAME: sourceblock = dense<0> : tensor<1xui8>
// CHECK-SAME: sources = ["nested.out"]
// CHECK-SAME: : (!rflow.output<none>) -> ()
// CHECK: #[[PORTLOC]] = loc("nested.out")
