// RUN: rflow-opt %s | FileCheck %s

// CHECK: rflow.preamble emit = source "static int test2 = 32;\0A" {origin = "Preamble2.lf"}
rflow.preamble emit = source "static int test2 = 32;\0A" {origin = "Preamble2.lf"}

rflow.reactor @WithPreamble {
    // CHECK: rflow.preamble emit = header "static int test = 42;\0A"
    rflow.preamble emit = header "static int test = 42;\0A"
}
