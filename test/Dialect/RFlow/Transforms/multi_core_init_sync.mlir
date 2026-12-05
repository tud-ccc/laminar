// RUN: rflow-opt %s -o /dev/null
// RUN: rflow-opt --rflow-to-qsrir="cores=2" %s -o %t
// RUN: FileCheck %s --implicit-check-not=rflow. < %t
// RUN: rflow-opt %t -o /dev/null
//
// With two cores, core 0 handles all INIT work (reactor state allocation).
// A sync point per non-zero core ensures those cores wait at the top of their
// startup function until core 0 has finished init.
//
// CHECK: qsrir.sync_point @sp_init_done_1
// CHECK-LABEL: func.func @init_0()
// CHECK: qsrir.signal @sp_init_done_1
// CHECK-LABEL: func.func @startup_1()
// CHECK: qsrir.await @sp_init_done_1

"rflow.reactor"() ({
    ^bb0(%out: !rflow.output<i32> loc("out")):
        %timer_offset = arith.constant 0 : i64
        %timer_period = arith.constant 1000000000 : i64
        %t = rflow.timer (%timer_offset, %timer_period) {offset_attr = 0 : i64, period_attr = 1000000000 : i64} : !rflow.timer loc("t")
        "rflow.reaction"(%t, %out) {
            effects = ["out"], observers = [],
            operand_segment_sizes = array<i32: 1, 0, 1>,
            sourceblock = dense<0> : tensor<1xui8>,
            sources = ["t"], sym_name = "send"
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
