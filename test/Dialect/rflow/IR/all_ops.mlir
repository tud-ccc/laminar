// RUN: rflow-opt %s
//
// Comprehensive test: every rflow op used in one coherent program.

"rflow.reactor"() ({
    ^bb0(%out: !rflow.output<i32> loc("out")):
        %threshold = rflow.parameter : i32 loc("threshold")

        %timer_offset = arith.constant 0 : i64
        %timer_period = arith.constant 1000000000 : i64
        %tick = rflow.timer (%timer_offset, %timer_period) {offset_attr = 0 : i64, period_attr = 1000000000 : i64} : !rflow.timer loc("tick")
        %boot  = rflow.startup          : !rflow.startup loc("boot")
        %bye   = rflow.shutdown         : !rflow.shutdown loc("bye")
        %zero = arith.constant 0 : i32
        %count = rflow.state %zero : i32 loc("count")
        %alert = rflow.action logical {max_pending_events = 20, min_spacing = 1000} : !rflow.action loc("alert")

        // startup: initialise state
        "rflow.reaction"(%boot, %count) {
            effects = [], observers = ["count"],
            operand_segment_sizes = array<i32: 1, 1, 0>,
            sourceblock = dense<0> : tensor<1xui8>,
            sources = ["boot"], sym_name = "on_boot"
        } : (!rflow.startup, i32) -> ()

        // tick: writes count, schedules alert, writes out
        "rflow.reaction"(%tick, %count, %alert, %out) {
            effects = ["alert", "out"], observers = ["count"],
            operand_segment_sizes = array<i32: 1, 1, 2>,
            sourceblock = dense<0> : tensor<1xui8>,
            sources = ["tick"], sym_name = "on_tick"
        } : (!rflow.timer, i32, !rflow.action, !rflow.output<i32>) -> ()


        // shutdown
        "rflow.reaction"(%bye, %count) {
            effects = [], observers = ["count"],
            operand_segment_sizes = array<i32: 1, 1, 0>,
            sourceblock = dense<0> : tensor<1xui8>,
            sources = ["bye"], sym_name = "on_bye"
        } : (!rflow.shutdown, i32) -> ()

}) {function_type = () -> (!rflow.output<i32>), input_names = [], output_names = ["out"], parameter_names = [], parametertypes = [], sym_name = "Sensor"} : () -> ()

"rflow.reactor"() ({
    ^bb0(%in: !rflow.input<i32> loc("in"), %forwarded: !rflow.output<i32> loc("forwarded")):
        %timer_offset = arith.constant 0 : i64
        %timer_period = arith.constant 1000000000 : i64
        %tick = rflow.timer (%timer_offset, %timer_period) {offset_attr = 0 : i64, period_attr = 1000000000 : i64} : !rflow.timer loc("tick")
        %zero = arith.constant 0 : i32
        %msg_count = rflow.state %zero : i32 loc("msg_count")

        "rflow.reaction"(%in, %msg_count, %forwarded) {
            effects = ["forwarded"], observers = ["msg_count"],
            operand_segment_sizes = array<i32: 1, 1, 1>,
            sourceblock = dense<0> : tensor<1xui8>,
            sources = ["in"], sym_name = "on_input"
        } : (!rflow.input<i32>, i32, !rflow.output<i32>) -> ()



        "rflow.reaction"(%tick) {
            effects = [], observers = [],
            operand_segment_sizes = array<i32: 1, 0, 0>,
            sourceblock = dense<0> : tensor<1xui8>,
            sources = ["tick"], sym_name = "on_tick"
        } : (!rflow.timer) -> ()

}) {function_type = (!rflow.input<i32>) -> (!rflow.output<i32>), input_names = ["in"], output_names = ["forwarded"], parameter_names = [], parametertypes = [], sym_name = "Monitor"} : () -> ()

"rflow.deployment"() ({
    ^bb0():
        %sensor = rflow.instance @Sensor() {platform = "PICO", logging = "INFO"} : () -> !rflow.instance loc("sensor")
        %monitor = rflow.instance @Monitor() {platform = "RIOT", joining_policy = "TIMER_ALIGNED"} : () -> !rflow.instance loc("monitor")
        rflow.connect(%sensor:output(0), %monitor:input(0)) {buffer = 10, maxwait = 100000000}
        rflow.connect(%sensor:output(0), %monitor:input(0)) {after = 500000000}
}) {function_type = () -> (), input_names = [], output_names = [], platform = "NATIVE", fast = true, build_type = "RELEASE", sym_name = "Main"} : () -> () loc("Main")
