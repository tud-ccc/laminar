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
// CHECK-DAG: qsrir.execute @Reactor_Source_generate(
// CHECK-DAG: qsrir.execute @Reactor_Worker_compute(
// CHECK-DAG: qsrir.execute @Reactor_Sink_aggregate(
// CHECK: qsrir.delay_until
// CHECK-LABEL: func.func @shutdown_0()
//
// Scatter-Gather benchmark: one Source broadcasts to 3 parallel Workers,
// each Worker feeds its own Sink instance.  A shared atomic counter in the
// runtime treats every aggregate call as one "gather event", so throughput
// is measured across the whole fan-out/fan-in.
//
//          ┌─ w0 ─ sink0 ─┐
//  Source ─┼─ w1 ─ sink1 ─┼─ (shared counter in runtime)
//          └─ w2 ─ sink2 ─┘
//
// NOTE: a single multi-input Sink (true gather at the reaction level) requires
// the QSRIR code generator to support multi-upstream task nodes.  Until then,
// three single-input Sink instances produce the correct throughput semantics.
//
// Compile with:
//   rflow-opt --rflow-to-qsrir-optimized="cores=2" scatter_gather.mlir > /tmp/sg.mlir
//   rflow-opt --qsrir-to-mlir --mlir-to-llvm /tmp/sg.mlir \
//     | mlir-translate --mlir-to-llvmir | llc -filetype=obj -o sg.o
//   clang sg.o eval/src/scatter_gather_runtime.o -lpthread -o scatter_gather

func.func private @__rflow_print_source_generate()
func.func private @__rflow_print_worker_on_init()
func.func private @__rflow_print_worker_compute()
func.func private @__rflow_print_sink_aggregate()

// Source fires its timer and broadcasts the same value to all three workers.
// The three return values are routed to w0, w1, w2 respectively.
func.func @Source_generate() -> (!qsrir.option<i32>, !qsrir.option<i32>, !qsrir.option<i32>) {
  func.call @__rflow_print_source_generate() : () -> ()
  %val = arith.constant 42 : i32
  %r0 = qsrir.some %val : i32 -> !qsrir.option<i32>
  %r1 = qsrir.some %val : i32 -> !qsrir.option<i32>
  %r2 = qsrir.some %val : i32 -> !qsrir.option<i32>
  return %r0, %r1, %r2 : !qsrir.option<i32>, !qsrir.option<i32>, !qsrir.option<i32>
}

func.func @Worker_on_init() {
  func.call @__rflow_print_worker_on_init() : () -> ()
  return
}

func.func @Worker_compute(%in: !qsrir.option<i32>) -> !qsrir.option<i32> {
  func.call @__rflow_print_worker_compute() : () -> ()
  return %in : !qsrir.option<i32>
}

func.func @Sink_aggregate(%in: !qsrir.option<i32>) {
  func.call @__rflow_print_sink_aggregate() : () -> ()
  return
}

// ── Source reactor ────────────────────────────────────────────────────────────
// One periodic reaction that produces three independent outputs in parallel.
"rflow.reactor"() ({
    ^bb0(%offset: i64 loc("offset"),
         %out0: !rflow.output<i32> loc("out0"),
         %out1: !rflow.output<i32> loc("out1"),
         %out2: !rflow.output<i32> loc("out2")):
        %timer_period = arith.constant 1 : i64
        %t = rflow.timer (%offset, %timer_period) {offset_attr = 0 : i64, period_attr = 1000000000 : i64} : !rflow.timer loc("t")
        "rflow.reaction"(%t, %out0, %out1, %out2) {
            effects = ["out0", "out1", "out2"], observers = [],
            operand_segment_sizes = array<i32: 1, 0, 3>,
            sourceblock = dense<0> : tensor<1xui8>,
            sources = ["t"], sym_name = "generate"
        } : (!rflow.timer, !rflow.output<i32>, !rflow.output<i32>, !rflow.output<i32>) -> ()
}) {function_type = () -> (!rflow.output<i32>, !rflow.output<i32>, !rflow.output<i32>),
    input_names = [], output_names = ["out0", "out1", "out2"],
    parameter_names = ["offset"], parametertypes = [i64],
    sym_name = "Source"} : () -> ()

// ── Worker reactor ────────────────────────────────────────────────────────────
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
            sources = ["in"], sym_name = "compute"
        } : (!rflow.input<i32>, !rflow.output<i32>) -> ()
}) {function_type = (!rflow.input<i32>) -> (!rflow.output<i32>),
    input_names = ["in"], output_names = ["out"],
    parameter_names = [], parametertypes = [],
    sym_name = "Worker"} : () -> ()

// ── Sink reactor ──────────────────────────────────────────────────────────────
// Single-input sink; three instances are deployed (one per Worker) so each
// has exactly one upstream, which is the current code-generator constraint.
// All three instances call __rflow_print_sink_aggregate(), which increments
// a shared atomic counter — the benchmark counts total aggregate events.
"rflow.reactor"() ({
    ^bb0(%in: !rflow.input<i32> loc("in")):
        "rflow.reaction"(%in) {
            effects = [], observers = [],
            operand_segment_sizes = array<i32: 1, 0, 0>,
            sourceblock = dense<0> : tensor<1xui8>,
            sources = ["in"], sym_name = "aggregate"
        } : (!rflow.input<i32>) -> ()
}) {function_type = (!rflow.input<i32>) -> (),
    input_names = ["in"], output_names = [],
    parameter_names = [], parametertypes = [],
    sym_name = "Sink"} : () -> ()

// ── Deployment ────────────────────────────────────────────────────────────────
"rflow.deployment"() ({
    ^bb0():
        %offset10 = arith.constant 10 : i64
        %s     = rflow.instance @Source(%offset10) : (i64) -> !rflow.instance loc("s")

        %w0    = rflow.instance @Worker() : () -> !rflow.instance loc("w0")
        %w1    = rflow.instance @Worker() : () -> !rflow.instance loc("w1")
        %w2    = rflow.instance @Worker() : () -> !rflow.instance loc("w2")

        %sink0 = rflow.instance @Sink() : () -> !rflow.instance loc("sink0")
        %sink1 = rflow.instance @Sink() : () -> !rflow.instance loc("sink1")
        %sink2 = rflow.instance @Sink() : () -> !rflow.instance loc("sink2")

        // Scatter: source fans out to each worker
        rflow.connect(%s:output(0), %w0:input(0))
        rflow.connect(%s:output(1), %w1:input(0))
        rflow.connect(%s:output(2), %w2:input(0))

        // Each worker's result reaches its own sink instance
        rflow.connect(%w0:output(0), %sink0:input(0))
        rflow.connect(%w1:output(0), %sink1:input(0))
        rflow.connect(%w2:output(0), %sink2:input(0))
}) {function_type = () -> (), input_names = [], output_names = [], sym_name = "Main"} : () -> () loc("Main")
