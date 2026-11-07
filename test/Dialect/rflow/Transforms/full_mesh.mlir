// RUN: rflow-opt %s -o /dev/null
// RUN: rflow-opt --rflow-to-qsrir %s -o %t
// RUN: FileCheck %s --implicit-check-not=rflow. --implicit-check-not=qsrir.sync_point --implicit-check-not=qsrir.signal --implicit-check-not=qsrir.await < %t
// RUN: rflow-opt %t -o /dev/null
//
// Default single-core lowering needs no cross-core synchronization.
// Check the converted IR structure, not runtime behavior or instance-state isolation.
// CHECK: qsrir.container
// CHECK-LABEL: func.func @init_0()
// CHECK: call @startup_0()
// CHECK-LABEL: func.func @startup_0()
// CHECK: call @periodic_0()
// CHECK-LABEL: func.func @periodic_0()
// CHECK: scf.while
// CHECK-DAG: qsrir.execute @Reactor_Node_generate(
// CHECK-DAG: qsrir.execute @Reactor_Node_receive_0(
// CHECK-DAG: qsrir.execute @Reactor_Node_receive_8(
// CHECK: qsrir.delay_until
// CHECK-LABEL: func.func @shutdown_0()
//
// Full-mesh benchmark: 10 nodes, each sending to all 9 peers every tick.
// Total messages per tick: 10 × 9 = 90.
// Terminates after 10 × 1000 = 10000 generate calls (90000 total messages).
//
// Connection mapping for pair (i, j), i ≠ j:
//   n_i.output(k) → n_j.input(m)
//   where k = j if j<i else j-1   (position of j in i's 9-peer list)
//         m = i if i<j else i-1   (position of i in j's 9-peer list)
//
// Compile with:
//   ./compile.sh ./test/Dialect/rflow/Transforms/full_mesh.mlir \
//               /tmp/fm.o eval/src/full_mesh_runtime.c 2

func.func private @__rflow_print_node_generate()
func.func private @__rflow_print_node_receive()

func.func @Node_generate() -> (!qsrir.option<i32>, !qsrir.option<i32>, !qsrir.option<i32>,
                               !qsrir.option<i32>, !qsrir.option<i32>, !qsrir.option<i32>,
                               !qsrir.option<i32>, !qsrir.option<i32>, !qsrir.option<i32>) {
  func.call @__rflow_print_node_generate() : () -> ()
  %val = arith.constant 1 : i32
  %r0 = qsrir.some %val : i32 -> !qsrir.option<i32>
  %r1 = qsrir.some %val : i32 -> !qsrir.option<i32>
  %r2 = qsrir.some %val : i32 -> !qsrir.option<i32>
  %r3 = qsrir.some %val : i32 -> !qsrir.option<i32>
  %r4 = qsrir.some %val : i32 -> !qsrir.option<i32>
  %r5 = qsrir.some %val : i32 -> !qsrir.option<i32>
  %r6 = qsrir.some %val : i32 -> !qsrir.option<i32>
  %r7 = qsrir.some %val : i32 -> !qsrir.option<i32>
  %r8 = qsrir.some %val : i32 -> !qsrir.option<i32>
  return %r0, %r1, %r2, %r3, %r4, %r5, %r6, %r7, %r8
      : !qsrir.option<i32>, !qsrir.option<i32>, !qsrir.option<i32>,
        !qsrir.option<i32>, !qsrir.option<i32>, !qsrir.option<i32>,
        !qsrir.option<i32>, !qsrir.option<i32>, !qsrir.option<i32>
}

func.func @Node_receive_0(%in: !qsrir.option<i32>) {
  func.call @__rflow_print_node_receive() : () -> ()
  return
}
func.func @Node_receive_1(%in: !qsrir.option<i32>) {
  func.call @__rflow_print_node_receive() : () -> ()
  return
}
func.func @Node_receive_2(%in: !qsrir.option<i32>) {
  func.call @__rflow_print_node_receive() : () -> ()
  return
}
func.func @Node_receive_3(%in: !qsrir.option<i32>) {
  func.call @__rflow_print_node_receive() : () -> ()
  return
}
func.func @Node_receive_4(%in: !qsrir.option<i32>) {
  func.call @__rflow_print_node_receive() : () -> ()
  return
}
func.func @Node_receive_5(%in: !qsrir.option<i32>) {
  func.call @__rflow_print_node_receive() : () -> ()
  return
}
func.func @Node_receive_6(%in: !qsrir.option<i32>) {
  func.call @__rflow_print_node_receive() : () -> ()
  return
}
func.func @Node_receive_7(%in: !qsrir.option<i32>) {
  func.call @__rflow_print_node_receive() : () -> ()
  return
}
func.func @Node_receive_8(%in: !qsrir.option<i32>) {
  func.call @__rflow_print_node_receive() : () -> ()
  return
}

// ── Node reactor ──────────────────────────────────────────────────────────────
// 1 timer-triggered generate reaction (9 outputs) + 9 input-triggered receive
// reactions (one per peer slot).  All 10 instances share these reaction bodies.
"rflow.reactor"() ({
    ^bb0(%offset: i64 loc("offset"),
         %in0: !rflow.input<i32> loc("in0"),
         %in1: !rflow.input<i32> loc("in1"),
         %in2: !rflow.input<i32> loc("in2"),
         %in3: !rflow.input<i32> loc("in3"),
         %in4: !rflow.input<i32> loc("in4"),
         %in5: !rflow.input<i32> loc("in5"),
         %in6: !rflow.input<i32> loc("in6"),
         %in7: !rflow.input<i32> loc("in7"),
         %in8: !rflow.input<i32> loc("in8"),
         %out0: !rflow.output<i32> loc("out0"),
         %out1: !rflow.output<i32> loc("out1"),
         %out2: !rflow.output<i32> loc("out2"),
         %out3: !rflow.output<i32> loc("out3"),
         %out4: !rflow.output<i32> loc("out4"),
         %out5: !rflow.output<i32> loc("out5"),
         %out6: !rflow.output<i32> loc("out6"),
         %out7: !rflow.output<i32> loc("out7"),
         %out8: !rflow.output<i32> loc("out8")):
        %timer_period = arith.constant 1 : i64
        %t = rflow.timer (%offset, %timer_period) {offset_attr = 0 : i64, period_attr = 1000000000 : i64} : !rflow.timer loc("t")
        "rflow.reaction"(%t,
                         %out0, %out1, %out2, %out3, %out4,
                         %out5, %out6, %out7, %out8) {
            effects = ["out0", "out1", "out2", "out3", "out4",
                       "out5", "out6", "out7", "out8"],
            observers = [],
            operand_segment_sizes = array<i32: 1, 0, 9>,
            sourceblock = dense<0> : tensor<1xui8>,
            sources = ["t"], sym_name = "generate"
        } : (!rflow.timer,
             !rflow.output<i32>, !rflow.output<i32>, !rflow.output<i32>,
             !rflow.output<i32>, !rflow.output<i32>, !rflow.output<i32>,
             !rflow.output<i32>, !rflow.output<i32>, !rflow.output<i32>) -> ()
        "rflow.reaction"(%in0) {
            effects = [], observers = [],
            operand_segment_sizes = array<i32: 1, 0, 0>,
            sourceblock = dense<0> : tensor<1xui8>,
            sources = ["in0"], sym_name = "receive_0"
        } : (!rflow.input<i32>) -> ()
        "rflow.reaction"(%in1) {
            effects = [], observers = [],
            operand_segment_sizes = array<i32: 1, 0, 0>,
            sourceblock = dense<0> : tensor<1xui8>,
            sources = ["in1"], sym_name = "receive_1"
        } : (!rflow.input<i32>) -> ()
        "rflow.reaction"(%in2) {
            effects = [], observers = [],
            operand_segment_sizes = array<i32: 1, 0, 0>,
            sourceblock = dense<0> : tensor<1xui8>,
            sources = ["in2"], sym_name = "receive_2"
        } : (!rflow.input<i32>) -> ()
        "rflow.reaction"(%in3) {
            effects = [], observers = [],
            operand_segment_sizes = array<i32: 1, 0, 0>,
            sourceblock = dense<0> : tensor<1xui8>,
            sources = ["in3"], sym_name = "receive_3"
        } : (!rflow.input<i32>) -> ()
        "rflow.reaction"(%in4) {
            effects = [], observers = [],
            operand_segment_sizes = array<i32: 1, 0, 0>,
            sourceblock = dense<0> : tensor<1xui8>,
            sources = ["in4"], sym_name = "receive_4"
        } : (!rflow.input<i32>) -> ()
        "rflow.reaction"(%in5) {
            effects = [], observers = [],
            operand_segment_sizes = array<i32: 1, 0, 0>,
            sourceblock = dense<0> : tensor<1xui8>,
            sources = ["in5"], sym_name = "receive_5"
        } : (!rflow.input<i32>) -> ()
        "rflow.reaction"(%in6) {
            effects = [], observers = [],
            operand_segment_sizes = array<i32: 1, 0, 0>,
            sourceblock = dense<0> : tensor<1xui8>,
            sources = ["in6"], sym_name = "receive_6"
        } : (!rflow.input<i32>) -> ()
        "rflow.reaction"(%in7) {
            effects = [], observers = [],
            operand_segment_sizes = array<i32: 1, 0, 0>,
            sourceblock = dense<0> : tensor<1xui8>,
            sources = ["in7"], sym_name = "receive_7"
        } : (!rflow.input<i32>) -> ()
        "rflow.reaction"(%in8) {
            effects = [], observers = [],
            operand_segment_sizes = array<i32: 1, 0, 0>,
            sourceblock = dense<0> : tensor<1xui8>,
            sources = ["in8"], sym_name = "receive_8"
        } : (!rflow.input<i32>) -> ()
}) {function_type = (!rflow.input<i32>, !rflow.input<i32>, !rflow.input<i32>,
                     !rflow.input<i32>, !rflow.input<i32>, !rflow.input<i32>,
                     !rflow.input<i32>, !rflow.input<i32>, !rflow.input<i32>) ->
                    (!rflow.output<i32>, !rflow.output<i32>, !rflow.output<i32>,
                     !rflow.output<i32>, !rflow.output<i32>, !rflow.output<i32>,
                     !rflow.output<i32>, !rflow.output<i32>, !rflow.output<i32>),
    input_names  = ["in0", "in1", "in2", "in3", "in4", "in5", "in6", "in7", "in8"],
    output_names = ["out0","out1","out2","out3","out4","out5","out6","out7","out8"],
    parameter_names = ["offset"], parametertypes = [i64],
    sym_name = "Node"} : () -> ()

// ── Deployment ────────────────────────────────────────────────────────────────
"rflow.deployment"() ({
    ^bb0():
        %off = arith.constant 0 : i64
        %n0 = rflow.instance @Node(%off) : (i64) -> !rflow.instance loc("n0")
        %n1 = rflow.instance @Node(%off) : (i64) -> !rflow.instance loc("n1")
        %n2 = rflow.instance @Node(%off) : (i64) -> !rflow.instance loc("n2")
        %n3 = rflow.instance @Node(%off) : (i64) -> !rflow.instance loc("n3")
        %n4 = rflow.instance @Node(%off) : (i64) -> !rflow.instance loc("n4")
        %n5 = rflow.instance @Node(%off) : (i64) -> !rflow.instance loc("n5")
        %n6 = rflow.instance @Node(%off) : (i64) -> !rflow.instance loc("n6")
        %n7 = rflow.instance @Node(%off) : (i64) -> !rflow.instance loc("n7")
        %n8 = rflow.instance @Node(%off) : (i64) -> !rflow.instance loc("n8")
        %n9 = rflow.instance @Node(%off) : (i64) -> !rflow.instance loc("n9")

        // ── n0 sends to n1..n9 (all go to input slot 0 of each target) ──────
        rflow.connect(%n0:output(0), %n1:input(0))
        rflow.connect(%n0:output(1), %n2:input(0))
        rflow.connect(%n0:output(2), %n3:input(0))
        rflow.connect(%n0:output(3), %n4:input(0))
        rflow.connect(%n0:output(4), %n5:input(0))
        rflow.connect(%n0:output(5), %n6:input(0))
        rflow.connect(%n0:output(6), %n7:input(0))
        rflow.connect(%n0:output(7), %n8:input(0))
        rflow.connect(%n0:output(8), %n9:input(0))

        // ── n1 sends to n0,n2..n9 ────────────────────────────────────────────
        rflow.connect(%n1:output(0), %n0:input(0))
        rflow.connect(%n1:output(1), %n2:input(1))
        rflow.connect(%n1:output(2), %n3:input(1))
        rflow.connect(%n1:output(3), %n4:input(1))
        rflow.connect(%n1:output(4), %n5:input(1))
        rflow.connect(%n1:output(5), %n6:input(1))
        rflow.connect(%n1:output(6), %n7:input(1))
        rflow.connect(%n1:output(7), %n8:input(1))
        rflow.connect(%n1:output(8), %n9:input(1))

        // ── n2 sends to n0,n1,n3..n9 ─────────────────────────────────────────
        rflow.connect(%n2:output(0), %n0:input(1))
        rflow.connect(%n2:output(1), %n1:input(1))
        rflow.connect(%n2:output(2), %n3:input(2))
        rflow.connect(%n2:output(3), %n4:input(2))
        rflow.connect(%n2:output(4), %n5:input(2))
        rflow.connect(%n2:output(5), %n6:input(2))
        rflow.connect(%n2:output(6), %n7:input(2))
        rflow.connect(%n2:output(7), %n8:input(2))
        rflow.connect(%n2:output(8), %n9:input(2))

        // ── n3 sends to n0..n2,n4..n9 ────────────────────────────────────────
        rflow.connect(%n3:output(0), %n0:input(2))
        rflow.connect(%n3:output(1), %n1:input(2))
        rflow.connect(%n3:output(2), %n2:input(2))
        rflow.connect(%n3:output(3), %n4:input(3))
        rflow.connect(%n3:output(4), %n5:input(3))
        rflow.connect(%n3:output(5), %n6:input(3))
        rflow.connect(%n3:output(6), %n7:input(3))
        rflow.connect(%n3:output(7), %n8:input(3))
        rflow.connect(%n3:output(8), %n9:input(3))

        // ── n4 sends to n0..n3,n5..n9 ────────────────────────────────────────
        rflow.connect(%n4:output(0), %n0:input(3))
        rflow.connect(%n4:output(1), %n1:input(3))
        rflow.connect(%n4:output(2), %n2:input(3))
        rflow.connect(%n4:output(3), %n3:input(3))
        rflow.connect(%n4:output(4), %n5:input(4))
        rflow.connect(%n4:output(5), %n6:input(4))
        rflow.connect(%n4:output(6), %n7:input(4))
        rflow.connect(%n4:output(7), %n8:input(4))
        rflow.connect(%n4:output(8), %n9:input(4))

        // ── n5 sends to n0..n4,n6..n9 ────────────────────────────────────────
        rflow.connect(%n5:output(0), %n0:input(4))
        rflow.connect(%n5:output(1), %n1:input(4))
        rflow.connect(%n5:output(2), %n2:input(4))
        rflow.connect(%n5:output(3), %n3:input(4))
        rflow.connect(%n5:output(4), %n4:input(4))
        rflow.connect(%n5:output(5), %n6:input(5))
        rflow.connect(%n5:output(6), %n7:input(5))
        rflow.connect(%n5:output(7), %n8:input(5))
        rflow.connect(%n5:output(8), %n9:input(5))

        // ── n6 sends to n0..n5,n7..n9 ────────────────────────────────────────
        rflow.connect(%n6:output(0), %n0:input(5))
        rflow.connect(%n6:output(1), %n1:input(5))
        rflow.connect(%n6:output(2), %n2:input(5))
        rflow.connect(%n6:output(3), %n3:input(5))
        rflow.connect(%n6:output(4), %n4:input(5))
        rflow.connect(%n6:output(5), %n5:input(5))
        rflow.connect(%n6:output(6), %n7:input(6))
        rflow.connect(%n6:output(7), %n8:input(6))
        rflow.connect(%n6:output(8), %n9:input(6))

        // ── n7 sends to n0..n6,n8,n9 ─────────────────────────────────────────
        rflow.connect(%n7:output(0), %n0:input(6))
        rflow.connect(%n7:output(1), %n1:input(6))
        rflow.connect(%n7:output(2), %n2:input(6))
        rflow.connect(%n7:output(3), %n3:input(6))
        rflow.connect(%n7:output(4), %n4:input(6))
        rflow.connect(%n7:output(5), %n5:input(6))
        rflow.connect(%n7:output(6), %n6:input(6))
        rflow.connect(%n7:output(7), %n8:input(7))
        rflow.connect(%n7:output(8), %n9:input(7))

        // ── n8 sends to n0..n7,n9 ────────────────────────────────────────────
        rflow.connect(%n8:output(0), %n0:input(7))
        rflow.connect(%n8:output(1), %n1:input(7))
        rflow.connect(%n8:output(2), %n2:input(7))
        rflow.connect(%n8:output(3), %n3:input(7))
        rflow.connect(%n8:output(4), %n4:input(7))
        rflow.connect(%n8:output(5), %n5:input(7))
        rflow.connect(%n8:output(6), %n6:input(7))
        rflow.connect(%n8:output(7), %n7:input(7))
        rflow.connect(%n8:output(8), %n9:input(8))

        // ── n9 sends to n0..n8 ───────────────────────────────────────────────
        rflow.connect(%n9:output(0), %n0:input(8))
        rflow.connect(%n9:output(1), %n1:input(8))
        rflow.connect(%n9:output(2), %n2:input(8))
        rflow.connect(%n9:output(3), %n3:input(8))
        rflow.connect(%n9:output(4), %n4:input(8))
        rflow.connect(%n9:output(5), %n5:input(8))
        rflow.connect(%n9:output(6), %n6:input(8))
        rflow.connect(%n9:output(7), %n7:input(8))
        rflow.connect(%n9:output(8), %n8:input(8))

}) {function_type = () -> (), input_names = [], output_names = [], sym_name = "Main"} : () -> () loc("Main")
