// RUN: rflow-opt %s
//
// Comprehensive test: every rflow op used in one coherent program.

"rflow.reactor"() ({
    ^bb0(%out: !rflow.output<i32> loc("out")):
        %threshold = rflow.parameter : i32 loc("threshold")

        %tick  = rflow.timer (0, 1000000000) : !rflow.timer loc("tick")
        %boot  = rflow.startup          : !rflow.trigger loc("boot")
        %bye   = rflow.shutdown         : !rflow.trigger loc("bye")
        %zero = arith.constant 0 : i32
        %count = rflow.state %zero : i32 loc("count")
        %alert = rflow.action logical {max_pending_events = 20, min_spacing = 1000} : !rflow.action loc("alert")

        // startup: initialise state
        "rflow.reaction"() ({
            ^bb0(%boot_s: !rflow.trigger, %count_o: i32):
                %zero_arg = arith.constant 0 : i32
                rflow.store %count_o, %zero_arg : i32, i32
        }) {function_type = (!rflow.trigger, i32) -> (), sources = ["boot"], observers = ["count"], effects = [], sym_name = "on_boot"} : () -> ()

        // tick: writes count, schedules alert, writes out
        "rflow.reaction"() ({
            ^bb0(%tick_s: !rflow.timer, %count_o: i32, %alert_e: !rflow.action, %out_e: !rflow.output<i32>):
                %cur  = rflow.load %count_o : i32 -> i32
                %one  = arith.constant 1 : i32
                %next = arith.addi %cur, %one : i32
                rflow.store %count_o, %next : i32, i32
                rflow.schedule %alert_e(%next : i32) delay = 1000000000
                rflow.store %out_e, %next : !rflow.output<i32>, i32
        }) {function_type = (!rflow.timer, i32) -> (!rflow.action, !rflow.output<i32>), sources = ["tick"], observers = ["count"], effects = ["alert", "out"], sym_name = "on_tick"} : () -> ()


        // shutdown
        "rflow.reaction"() ({
            ^bb0(%bye_s: !rflow.trigger, %count_o: i32):
                %final = rflow.load %count_o : i32 -> i32
        }) {function_type = (!rflow.trigger, i32) -> (), sources = ["bye"], observers = ["count"], effects = [], sym_name = "on_bye"} : () -> ()

}) {function_type = () -> (!rflow.output<i32>), input_names = [], output_names = ["out"], sym_name = "Sensor"} : () -> ()

"rflow.reactor"() ({
    ^bb0(%in: !rflow.input<i32> loc("in"), %forwarded: !rflow.output<i32> loc("forwarded")):
        %tick      = rflow.timer (0, 1000000000) : !rflow.timer loc("tick")
        %zero = arith.constant 0 : i32
        %msg_count = rflow.state %zero : i32 loc("msg_count")

        "rflow.reaction"() ({
            ^bb0(%in_s: !rflow.input<i32>, %msg_count_o: i32, %forwarded_e: !rflow.output<i32>):
                %read = rflow.load %in_s : !rflow.input<i32> -> i32
                %old  = rflow.load %msg_count_o : i32 -> i32
                %one  = arith.constant 1 : i32
                %new  = arith.addi %old, %one : i32
                rflow.store %msg_count_o, %new : i32, i32
                %zero_arg = arith.constant 0 : i32
                %cond = arith.cmpi sge, %read, %zero_arg : i32
                rflow.store %forwarded_e, %read : !rflow.output<i32>, i32
        }) {function_type = (!rflow.input<i32>, i32) -> (!rflow.output<i32>), sources = ["in"], observers = ["msg_count"], effects = ["forwarded"], sym_name = "on_input"} : () -> ()



        "rflow.reaction"() ({
            ^bb0(%tick_s: !rflow.timer):
                %el        = rflow.time elapsed logical  : i64
                %lt        = rflow.time logical          : i64
                %pt        = rflow.time physical         : i64
                %ep        = rflow.time elapsed physical : i64
                %t, %micro = rflow.time tag              : i64, i32
        }) {function_type = (!rflow.timer) -> (), sources = ["tick"], observers = [], effects = [], sym_name = "on_tick"} : () -> ()

}) {function_type = (!rflow.input<i32>) -> (!rflow.output<i32>), input_names = ["in"], output_names = ["forwarded"], sym_name = "Monitor"} : () -> ()

"rflow.deployment"() ({
    ^bb0():
        %sensor = rflow.instance @Sensor() {platform = "PICO", logging = "INFO"} loc("sensor")
        %monitor = rflow.instance @Monitor() {platform = "RIOT", joining_policy = "TIMER_ALIGNED"} loc("monitor")
        rflow.connect(%sensor:output(0), %monitor:input(0)) {buffer = 10, maxwait = 100000000}
        rflow.connect(%sensor:output(0), %monitor:input(0)) after = 500000000
}) {function_type = () -> (), input_names = [], output_names = [], platform = "NATIVE", fast = true, build_type = "RELEASE", sym_name = "Main"} : () -> () loc("Main")
