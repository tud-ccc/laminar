// RUN: rflow-opt %s | FileCheck %s

module {
  // sourceelement_23: "static int test2 = 32;\n"
  // CHECK: rflow.preamble @preamble0
  // CHECK-SAME: sourceblock = dense_resource<sourceelement_23> : tensor<23xui8>
  "rflow.preamble"() {
    sourceblock = dense_resource<sourceelement_23> : tensor<23xui8>,
    sym_name = "preamble0"
  } : () -> ()

  // sourceelement_22: "static int test = 42;\n"
  // CHECK: rflow.preamble @preamble1
  // CHECK-SAME: sourceblock = dense_resource<sourceelement_22> : tensor<22xui8>
  "rflow.preamble"() {
    sourceblock = dense_resource<sourceelement_22> : tensor<22xui8>,
    sym_name = "preamble1"
  } : () -> ()

  "rflow.reactor"() ({
  ^bb0:
    // CHECK: rflow.preamble_include @preamble0
    rflow.preamble_include @preamble0
    // CHECK: rflow.preamble_include @preamble1
    rflow.preamble_include @preamble1
  }) {
    function_type = () -> (),
    input_names = [],
    output_names = [],
    parameter_names = [],
    parametertypes = [],
    sym_name = "WithPreamble"
  } : () -> ()

  "rflow.reactor"() ({
  ^bb0(%in: !rflow.input<i32> loc("in")):
    // CHECK: rflow.preamble_include @preamble0
    rflow.preamble_include @preamble0
  }) {
    function_type = (!rflow.input<i32>) -> (),
    input_names = ["in"],
    output_names = [],
    parameter_names = [],
    parametertypes = [],
    sym_name = "OtherPreambleTarget"
  } : () -> ()
}

{-#
  dialect_resources: {
    builtin: {
      sourceelement_23: "0x0100000073746174696320696E74207465737432203D2033323B0A",
      sourceelement_22: "0x0100000073746174696320696E742074657374203D2034323B0A"
    }
  }
#-}
