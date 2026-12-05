// RUN: rflow-opt %s -o /dev/null
// RUN: rflow-opt --rflow-to-qsrir %s -o %t
// RUN: FileCheck %s --implicit-check-not=rflow. < %t
// RUN: rflow-opt %t -o /dev/null
//
// Two reactions in the same reactor both declare the same output port as an
// effect.  They must share a single data container rather than creating two
// separate ones, so the downstream reaction always reads the last-written value.
//
// CHECK: qsrir.container
// CHECK: qsrir.sync_point
// CHECK-LABEL: func.func @init_0()
// CHECK-LABEL: func.func @startup_0()
// CHECK-LABEL: func.func @periodic_0()
// CHECK-DAG: qsrir.execute @Reactor_Sender_r1(
// CHECK-DAG: qsrir.execute @Reactor_Sender_r2(
// CHECK-DAG: qsrir.execute @Reactor_Receiver_handle(
// CHECK-LABEL: func.func @shutdown_0()

"rflow.reactor"() ({
    ^bb0(%out: !rflow.output<i32> loc("out")):
        %timer_offset = arith.constant 0 : i64
        %timer_period = arith.constant 1000000000 : i64
        %t = rflow.timer (%timer_offset, %timer_period) {offset_attr = 0 : i64, period_attr = 1000000000 : i64} : !rflow.timer loc("t")
        "rflow.reaction"(%t, %out) {
            effects = ["out"], observers = [],
            operand_segment_sizes = array<i32: 1, 0, 1>,
            sourceblock = dense<0> : tensor<1xui8>,
            sources = ["t"], sym_name = "r1"
        } : (!rflow.timer, !rflow.output<i32>) -> ()
        "rflow.reaction"(%t, %out) {
            effects = ["out"], observers = [],
            operand_segment_sizes = array<i32: 1, 0, 1>,
            sourceblock = dense<0> : tensor<1xui8>,
            sources = ["t"], sym_name = "r2"
        } : (!rflow.timer, !rflow.output<i32>) -> ()
}) {function_type = () -> (!rflow.output<i32>),
    input_names = [], output_names = ["out"],
    parameter_names = [], parametertypes = [],
    sym_name = "Sender"} : () -> ()

"rflow.reactor"() ({
    ^bb0(%in: !rflow.input<i32> loc("in")):
        "rflow.reaction"(%in) {
            effects = [], observers = [],
            operand_segment_sizes = array<i32: 1, 0, 0>,
            sourceblock = dense<0> : tensor<1xui8>,
            sources = ["in"], sym_name = "handle"
        } : (!rflow.input<i32>) -> ()
}) {function_type = (!rflow.input<i32>) -> (),
    input_names = ["in"], output_names = [],
    parameter_names = [], parametertypes = [],
    sym_name = "Receiver"} : () -> ()

"rflow.deployment"() ({
    ^bb0():
        %s = rflow.instance @Sender() : () -> !rflow.instance loc("s")
        %r = rflow.instance @Receiver() : () -> !rflow.instance loc("r")
        rflow.connect(%s:output(0), %r:input(0))
}) {function_type = () -> (), input_names = [], output_names = [], sym_name = "Main"} : () -> () loc("Main")
