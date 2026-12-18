// RUN: rflow-opt %s -o /dev/null
// RUN: rflow-opt --rflow-to-qsrir %s -o %t
// RUN: FileCheck %s --implicit-check-not=rflow. --implicit-check-not=qsrir.sync_point --implicit-check-not=qsrir.signal --implicit-check-not=qsrir.await < %t
// RUN: rflow-opt %t -o /dev/null
//
// Check the converted IR structure, not runtime behavior or instance-state isolation.
// The 1000 ns delays exceed the 1 ns timer period, so the event queue after
// the first batch never recurs; this used to hang the hyperperiod search.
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
//
// Verify RFlow input and conversion of the reactor topology to QSRIR.

// TODO(reaction-bodies): The declarations and func.func bodies below are
// temporary print-only reaction implementations added for end-to-end testing.
// Remove them once the rflow dialect supports inline reaction body regions.
// The __rflow_print_* functions are implemented in runtime.c.

func.func private @__rflow_print_sender_send()
func.func private @__rflow_print_receiver_handle()
func.func private @__rflow_print_filter_on_init()
func.func private @__rflow_print_filter_process()

func.func @Sender_send() -> !qsrir.option<i32> {
  func.call @__rflow_print_sender_send() : () -> ()
  %val = arith.constant 42 : i32
  %result = qsrir.some %val : i32 -> !qsrir.option<i32>
  return %result : !qsrir.option<i32>
}

func.func @Receiver_handle(%in: !qsrir.option<i32>) {
  func.call @__rflow_print_receiver_handle() : () -> ()
  return
}

func.func @Filter_on_init() {
  func.call @__rflow_print_filter_on_init() : () -> ()
  return
}

func.func @Filter_process(%in: !qsrir.option<i32>) -> !qsrir.option<i32> {
  func.call @__rflow_print_filter_process() : () -> ()
  return %in : !qsrir.option<i32>
}

"rflow.reactor"() ({
    ^bb0(%offset: i64 loc("offset"), %out: !rflow.output<i32> loc("out")):
        %timer_period = arith.constant 1 : i64
        %t = rflow.timer (%offset, %timer_period) {offset_attr = 0 : i64, period_attr = 1000000000 : i64} : !rflow.timer loc("t")
        "rflow.reaction"(%t, %out) {
            effects = ["out"], observers = [],
            operand_segment_sizes = array<i32: 1, 0, 1>,
            sourceblock = dense<0> : tensor<1xui8>,
            sources = ["t"], sym_name = "send"
        } : (!rflow.timer, !rflow.output<i32>) -> ()
}) {function_type = () -> (!rflow.output<i32>), input_names = [], output_names = ["out"], parameter_names = ["offset"], parametertypes = [i64], sym_name = "Sender"} : () -> ()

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
        %offset10 = arith.constant 10 : i64
        %s = rflow.instance @Sender(%offset10) : (i64) -> !rflow.instance loc("s")
        %r = rflow.instance @Receiver() : () -> !rflow.instance loc("r")
        rflow.connect(%s:output(0), %r:input(0))

        %offset0 = arith.constant 0 : i64
        %src = rflow.instance @Sender(%offset10) : (i64) -> !rflow.instance loc("src")
        %f1 = rflow.instance @Filter() : () -> !rflow.instance loc("f1")
        %f2 = rflow.instance @Filter() : () -> !rflow.instance loc("f2")
        %sink1 = rflow.instance @Receiver() : () -> !rflow.instance loc("sink1")
        %sink2 = rflow.instance @Receiver() : () -> !rflow.instance loc("sink2")
        rflow.connect(%src:output(0), %f1:input(0))
        rflow.connect(%f1:output(0), %sink1:input(0)) {after = 1000}
        rflow.connect(%src:output(0), %f2:input(0))
        rflow.connect(%f2:output(0), %sink2:input(0)) {after = 1000}
}) {function_type = () -> (), input_names = [], output_names = [], sym_name = "Main"} : () -> () loc("Main")
