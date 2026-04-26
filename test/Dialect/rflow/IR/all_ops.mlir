// RUN: rflow-opt %s
//
// Comprehensive test: every rflow op used in one coherent program.
//
// Scenario: a temperature monitoring pipeline
//   @Sensor   — reads a temperature value every second, schedules an alert
//               action when temperature exceeds threshold
//   @Monitor  — receives temperature, logs it, exercises all time query ops
//   @Main     — wires Sensor -> Monitor, uses delayed connection

//
// Reactor 1: Sensor
//

rflow.reactor @Sensor outputs(%out: !rflow.output<i32>) {
    rflow.parameter @threshold : i32 = 100 : i32

    %tick  = rflow.timer(0, 1 sec)   : !rflow.timer
    %boot  = rflow.startup            : !rflow.trigger
    %bye   = rflow.shutdown           : !rflow.trigger

    %count = rflow.state : i32 = 0
    %alert = rflow.action logical     : !rflow.action

    // startup: initialise state
     rflow.reaction @on_boot(%boot_arg: !rflow.trigger, %s: i32) {
        %zero = arith.constant 0 : i32
        rflow.store %zero to %s : i32 -> i32
        rflow.print "Sensor started\00"
        rflow.yield
    }

    // tick: reaction produces SSA value
    %tick_val = rflow.reaction @on_tick(%tick_arg: !rflow.timer, %s: i32) -> i32 {
        %cur  = rflow.load %s : i32 -> i32
        %one  = arith.constant 1 : i32
        %next = arith.addi %cur, %one : i32
        %f = rflow.cast %next : i32 to f64
        rflow.yield %next : i32
    }

    // use %tick_val at reactor level
    rflow.store %tick_val to %count : i32 -> i32
    rflow.schedule %alert(%tick_val : i32) delay = 1000000000
    rflow.output %tick_val to %out : i32 -> !rflow.output<i32>

    // shutdown: print final count and stop
     rflow.reaction @on_bye(%bye_arg: !rflow.trigger, %s: i32) {
        %final = rflow.load %s : i32 -> i32
        rflow.print %final : i32
        rflow.request_stop
        rflow.yield
    }
}

//
// Reactor 2: Monitor
//

rflow.reactor @Monitor inputs(%in: !rflow.input<i32>) outputs(%forwarded: !rflow.output<i32>) {

    %tick      = rflow.timer(0, 1 sec) : !rflow.timer
    %msg_count = rflow.state : i32 = 0

    // receive temperature, log it, forward
%fwd_val = rflow.reaction @on_input(%port: !rflow.input<i32>, %mc: i32) -> i32 {
        %read = rflow.input %port : !rflow.input<i32> -> i32

        %old = rflow.load %mc : i32 -> i32
        %one = arith.constant 1 : i32
        %new = arith.addi %old, %one : i32
        rflow.store %new to %mc : i32 -> i32

        rflow.log "info" "received temperature" %read : i32

        %zero = arith.constant 0 : i32
        %cond = arith.cmpi sge, %read, %zero : i32
        rflow.assert %cond, "temperature must be non-negative"

        %has_in = rflow.present %read : i32 -> i1

        rflow.yield %read : i32
    }
    rflow.output %fwd_val to %forwarded : i32 -> !rflow.output<i32>

    // time queries
    %elapsed = rflow.reaction @on_tick(%tick_arg: !rflow.timer) -> i64 {
        %el        = rflow.time elapsed logical  : i64
        %lt        = rflow.time logical          : i64
        %pt        = rflow.time physical         : i64
        %ep        = rflow.time elapsed physical : i64
        %t, %micro = rflow.time tag              : i64, i32

        rflow.print %lt, %pt : i64, i64
        rflow.yield %el : i64
    }
}

//
// Reactor 3: Main (top-level)
//

rflow.reactor @Main() main {
    rflow.instance @Sensor as @sensor
    rflow.instance @Monitor as @monitor
    rflow.connect @sensor output("out") -> @monitor input("in") : i32
    rflow.connect @sensor output("out") -> @monitor input("in") : i32 after = 500000000
}