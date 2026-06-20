// RUN: rflow-opt %s | FileCheck %s

// CHECK: rflow.preamble @Shared emit = header "typedef int shared_type;\0A"
rflow.preamble @Shared emit = header "typedef int shared_type;\0A"

// CHECK: rflow.preamble @LocalHelper emit = source "static int helper;\0A"
rflow.preamble @LocalHelper emit = source "static int helper;\0A"

rflow.reactor @WithPreamble {
    // CHECK: rflow.preamble_include @Shared
    rflow.preamble_include @Shared
    // CHECK: rflow.preamble_include @LocalHelper
    rflow.preamble_include @LocalHelper
    // CHECK: rflow.preamble emit = source "static int local_helper;\0A"
    rflow.preamble emit = source "static int local_helper;\0A"
}

// CHECK: rflow.reactor @OtherPreambleTarget inputs(%in: !rflow.input<i32>)
rflow.reactor @OtherPreambleTarget inputs(%in: !rflow.input<i32>) {
    // CHECK: rflow.preamble_include @Shared
    rflow.preamble_include @Shared
}
