// RUN: rflow-opt %s | FileCheck %s

// CHECK: rflow.preamble @FilePreamble emit = source "static int test2 = 32;\0A"
rflow.preamble @FilePreamble emit = source "static int test2 = 32;\0A"

// CHECK: rflow.preamble @ReactorPreamble emit = source "static int test = 42;\0A"
rflow.preamble @ReactorPreamble emit = source "static int test = 42;\0A"

rflow.reactor @WithPreamble {
    // CHECK: rflow.preamble_include @FilePreamble
    rflow.preamble_include @FilePreamble
    // CHECK: rflow.preamble_include @ReactorPreamble
    rflow.preamble_include @ReactorPreamble
}

// CHECK: rflow.reactor @OtherPreambleTarget inputs(%in: !rflow.input<i32>)
rflow.reactor @OtherPreambleTarget inputs(%in: !rflow.input<i32>) {
    // CHECK: rflow.preamble_include @FilePreamble
    rflow.preamble_include @FilePreamble
}
