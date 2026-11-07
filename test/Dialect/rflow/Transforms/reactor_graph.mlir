// RUN: rflow-opt %s -o /dev/null
// RUN: rflow-opt --rflow-to-qsrir %s -o %t
// RUN: FileCheck %s --implicit-check-not=rflow. --implicit-check-not=qsrir.sync_point --implicit-check-not=qsrir.signal --implicit-check-not=qsrir.await < %t
// RUN: rflow-opt %t -o /dev/null
// RUN: rflow-opt --rflow-to-qsrir="cores=2" %s -o %t.multicore
// RUN: FileCheck %s --check-prefix=MULTI --implicit-check-not=rflow. < %t.multicore
// RUN: rflow-opt %t.multicore -o /dev/null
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
// CHECK-DAG: qsrir.execute @Reactor_Sender_send(
// CHECK-DAG: qsrir.execute @Reactor_Filter_process(
// CHECK-DAG: qsrir.execute @Reactor_Receiver_handle(
// CHECK: qsrir.delay_until
// CHECK-LABEL: func.func @shutdown_0()
// Two-core lowering must signal and await the same periodic dependency
// across the two core functions. Capture the symbol instead of its numeric ID.
// MULTI: qsrir.sync_point [[SYNC:@sp_periodic_e[0-9]+]]
// MULTI-LABEL: func.func @periodic_0()
// MULTI: qsrir.signal [[SYNC]]{{[[:space:]]*$}}
// MULTI-LABEL: func.func @shutdown_0()
// MULTI-LABEL: func.func @periodic_1()
// MULTI: qsrir.await [[SYNC]]{{[[:space:]]*$}}
// MULTI-LABEL: func.func @shutdown_1()
//
// TODO: QSRIR currently shares state containers between instances of the same
// reactor type. Add instance-state isolation checks when that lowering is fixed.
//
// Verify RFlow input and conversion of the reactor topology to QSRIR.

"rflow.reactor"() ({
    ^bb0(%out: !rflow.output<i32> loc("out")):
        %timer_offset = arith.constant 0 : i64
        %timer_period = arith.constant 1000000000 : i64
        %t = rflow.timer (%timer_offset, %timer_period) : !rflow.timer loc("t")
        "rflow.reaction"(%t, %out) {
            effects = ["out"], observers = [],
            operand_segment_sizes = array<i32: 1, 0, 1>,
            sourceblock = dense<0> : tensor<1xui8>,
            sources = ["t"], sym_name = "send"
        } : (!rflow.timer, !rflow.output<i32>) -> ()
}) {function_type = () -> (!rflow.output<i32>), input_names = [], output_names = ["out"], parameter_names = [], parametertypes = [], sym_name = "Sender"} : () -> ()

"rflow.reactor"() ({
    ^bb0(%in: !rflow.input<i32> loc("in")):
        "rflow.reaction"(%in) {
            effects = [], observers = [],
            operand_segment_sizes = array<i32: 1, 0, 0>,
            sourceblock = dense<0> : tensor<1xui8>,
            sources = ["in"], sym_name = "handle"
        } : (!rflow.input<i32>) -> ()
}) {function_type = (!rflow.input<i32>) -> (), input_names = ["in"], output_names = [], parameter_names = [], parametertypes = [], sym_name = "Receiver"} : () -> ()

"rflow.reactor"() ({
    ^bb0(%in: !rflow.input<i32> loc("in"), %out: !rflow.output<i32> loc("out")):
        %init = rflow.startup : !rflow.startup loc("init")
        "rflow.reaction"(%init) {
            effects = [], observers = [],
            operand_segment_sizes = array<i32: 1, 0, 0>,
            sourceblock = dense<0> : tensor<1xui8>,
            sources = ["init"], sym_name = "on_init"
        } : (!rflow.startup) -> ()
        "rflow.reaction"(%in, %out) {
            effects = ["out"], observers = [],
            operand_segment_sizes = array<i32: 1, 0, 1>,
            sourceblock = dense<0> : tensor<1xui8>,
            sources = ["in"], sym_name = "process"
        } : (!rflow.input<i32>, !rflow.output<i32>) -> ()
}) {function_type = (!rflow.input<i32>) -> (!rflow.output<i32>), input_names = ["in"], output_names = ["out"], parameter_names = [], parametertypes = [], sym_name = "Filter"} : () -> ()

"rflow.deployment"() ({
    ^bb0():
        %s = rflow.instance @Sender() : () -> !rflow.instance loc("s")
        %r = rflow.instance @Receiver() : () -> !rflow.instance loc("r")
        rflow.connect(%s:output(0), %r:input(0))

        %src = rflow.instance @Sender() : () -> !rflow.instance loc("src")
        %f1 = rflow.instance @Filter() : () -> !rflow.instance loc("f1")
        %f2 = rflow.instance @Filter() : () -> !rflow.instance loc("f2")
        %sink1 = rflow.instance @Receiver() : () -> !rflow.instance loc("sink1")
        %sink2 = rflow.instance @Receiver() : () -> !rflow.instance loc("sink2")
        rflow.connect(%src:output(0), %f1:input(0))
        rflow.connect(%f1:output(0), %sink1:input(0)) {after = 1000}
        rflow.connect(%src:output(0), %f2:input(0))
        rflow.connect(%f2:output(0), %sink2:input(0)) {after = 1000}
}) {function_type = () -> (), input_names = [], output_names = [], sym_name = "Main"} : () -> () loc("Main")
