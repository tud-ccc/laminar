// RUN: rflow-opt %s | FileCheck %s

// CHECK: rflow.preamble emit = source "static int test2 = 32;\0A"
rflow.preamble emit = source "static int test2 = 32;\0A"

rflow.reactor @WithPreamble {
    // CHECK: rflow.preamble emit = header "static int test = 42;\0A"
    rflow.preamble emit = header "static int test = 42;\0A"
}
