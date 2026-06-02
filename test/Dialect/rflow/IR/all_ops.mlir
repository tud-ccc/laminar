// RUN: rflow-opt %s
//
// Comprehensive test: every rflow op used in one coherent program.

rflow.reactor @Sensor outputs(%out: !rflow.output<i32>) {
    rflow.parameter @threshold : i32

    %tick  = rflow.timer(0, 1 sec) : !rflow.timer
    %boot  = rflow.startup          : !rflow.trigger
    %bye   = rflow.shutdown         : !rflow.trigger
    %count = rflow.state @count: i32 = 0
    %alert = rflow.action @alert logical {max_pending_events = 20, min_spacing = 1000} : !rflow.action

    // startup: initialise state
    rflow.reaction @on_boot
        triggers(%boot: !rflow.trigger)
        observes()
        sources() {
        %zero = arith.constant 0 : i32
        rflow.store %count, %zero : i32, i32
        rflow.print "Sensor started\00"
    }

    // tick: writes count, schedules alert, writes out
    rflow.reaction @on_tick
        triggers(%tick: !rflow.timer)
        observes()
        sources(%alert: !rflow.action, %out: !rflow.output<i32>) {
        %cur  = rflow.load %count : i32 -> i32
        %one  = arith.constant 1 : i32
        %next = arith.addi %cur, %one : i32
        %f = rflow.cast %next : i32 to f64
        rflow.store %count, %next : i32, i32
        rflow.schedule %alert(%next : i32) delay = 1000000000
        rflow.store %out, %next : !rflow.output<i32>, i32
    }

    // shutdown
    rflow.reaction @on_bye
        triggers(%bye: !rflow.trigger)
        observes()
        sources() {
        %final = rflow.load %count : i32 -> i32
        rflow.print %final : i32
        rflow.request_stop
    }
}

rflow.reactor @Monitor inputs(%in: !rflow.input<i32>) outputs(%forwarded: !rflow.output<i32>) {
    %tick      = rflow.timer(0, 1 sec) : !rflow.timer
    %msg_count = rflow.state @msg_count : i32 = 0

    rflow.reaction @on_input
        triggers(%in: !rflow.input<i32>)
        observes()
        sources(%forwarded: !rflow.output<i32>) {
        %read = rflow.input %in : !rflow.input<i32> -> i32
        %old  = rflow.load %msg_count : i32 -> i32
        %one  = arith.constant 1 : i32
        %new  = arith.addi %old, %one : i32
        rflow.store %msg_count, %new : i32, i32
        rflow.log "info" "received temperature" %read : i32
        %zero = arith.constant 0 : i32
        %cond = arith.cmpi sge, %read, %zero : i32
        rflow.assert %cond, "temperature must be non-negative"
        %has_in = rflow.present %read : i32 -> i1
        rflow.store %forwarded, %read : !rflow.output<i32>, i32
    }

    rflow.reaction @on_tick
        triggers(%tick: !rflow.timer)
        observes()
        sources() {
        %el        = rflow.time elapsed logical  : i64
        %lt        = rflow.time logical          : i64
        %pt        = rflow.time physical         : i64
        %ep        = rflow.time elapsed physical : i64
        %t, %micro = rflow.time tag              : i64, i32
        rflow.print %lt, %pt : i64, i64
    }
}

rflow.deployment @Main attributes {platform = "NATIVE", fast = true, build_type = "RELEASE"} {
    rflow.instance @Sensor  as @sensor (threshold = 100 : i32){platform = "PICO", logging = "INFO"}
    rflow.instance @Monitor as @monitor {platform = "RIOT", joining_policy = "TIMER_ALIGNED"}
    rflow.connect @sensor output(0) -> @monitor input(0) : i32 {buffer = 10, maxwait = 100000000}
    rflow.connect @sensor output(0) -> @monitor input(0) : i32 after = 500000000
}