// RUN: rflow-opt %s | FileCheck %s

// CHECK: rflow.preamble @FilePreamble emit = source "static int test2 = 32;\0A"
rflow.preamble @FilePreamble emit = source "static int test2 = 32;\0A"

// CHECK: rflow.preamble @ReactorPreamble emit = source "static int test = 42;\0A"
rflow.preamble @ReactorPreamble emit = source "static int test = 42;\0A"

"rflow.reactor"() ({
    ^bb0():
    // CHECK: rflow.preamble_include @FilePreamble
    rflow.preamble_include @FilePreamble
    // CHECK: rflow.preamble_include @ReactorPreamble
    rflow.preamble_include @ReactorPreamble
}) {function_type = () -> (), input_names = [], output_names = [], parameter_names = [], parametertypes = [], sym_name = "WithPreamble"} : () -> ()

// CHECK: rflow.reactor @OtherPreambleTarget inputs(%in: !rflow.input<i32>)
"rflow.reactor"() ({
    ^bb0(%in: !rflow.input<i32> loc("in")):
    // CHECK: rflow.preamble_include @FilePreamble
    rflow.preamble_include @FilePreamble
}) {function_type = (!rflow.input<i32>) -> (), input_names = ["in"], output_names = [], parameter_names = [], parametertypes = [], sym_name = "OtherPreambleTarget"} : () -> ()
