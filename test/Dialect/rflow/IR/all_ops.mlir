// RUN: rflow-opt %s
//
// Comprehensive test: every rflow op used in one coherent program.
//
// Scenario: a temperature monitoring pipeline
//   @Sensor   — reads a temperature value every second, schedules an alert
//               action when temperature exceeds threshold
//   @Monitor  — receives temperature, logs it, checks alert action,
//               exercises all time query ops
//   @Main     — wires Sensor -> Monitor, uses delayed connection

// 
// Reactor 1: Sensor
// Ops: reactor, trigger(timer/startup/shutdown), state, action,
//      parameter, output, reaction, yield,
//      load, store, schedule, print, cast, request_stop
// 

rflow.reactor @Sensor() -> (%out: !rflow.output<i32>) {
    rflow.parameter @threshold : i32 = 100 : i32

    rflow.trigger @tick   timer (0, 1 sec)
    rflow.trigger @boot   startup
    rflow.trigger @bye    shutdown

    rflow.state @count : i32 = 0
    rflow.action @alert logical : i32

    // startup: initialise state
    rflow.reaction @on_boot() {
        %zero = arith.constant 0 : i32
        rflow.store @count = %zero : i32
        rflow.print "Sensor started\00"
        rflow.yield
    } {triggers = [@boot]}

    // tick: reaction produces SSA value, used at reactor level
    // for store and schedule — demonstrating ReactionOp as SSA producer
    %tick_val = rflow.reaction @on_tick() -> i32 {
        %cur  = rflow.load @count : i32
        %one  = arith.constant 1 : i32
        %next = arith.addi %cur, %one : i32

        // cast i32 to f64 for demonstration
        %f = rflow.cast %next : i32 to f64

        rflow.yield %next : i32
    } {triggers = [@tick]}

    // use %tick_val at reactor level: persist and schedule alert
    rflow.store @count = %tick_val : i32
    rflow.schedule @alert(%tick_val : i32) delay = 1000000000
    rflow.output %tick_val to %out : i32 -> !rflow.output<i32>

    // shutdown: print final count and stop
    rflow.reaction @on_bye() {
        %final = rflow.load @count : i32
        rflow.print %final : i32
        rflow.request_stop
        rflow.yield
    } {triggers = [@bye]}
}

// 
// Reactor 2: Monitor
// Ops: reactor, input, trigger(timer), state, reaction, yield,
//      load, store, set, log, assert,
//      present(port), present(symbol), time(all 5 variants)
// 

rflow.reactor @Monitor(%in: !rflow.input<i32>) -> (%forwarded: !rflow.output<i32>) {

    rflow.trigger @tick timer (0, 1 sec)
    rflow.state @msg_count : i32 = 0
    rflow.action @alert logical : i32

    // receive temperature, log it, forward via set
    rflow.reaction @on_input(%val: i32, %fwd: i32, %port: !rflow.input<i32>) {
        %read = rflow.input %port : !rflow.input<i32> -> i32
        // load/store state
        %old = rflow.load @msg_count : i32
        %one = arith.constant 1 : i32
        %new = arith.addi %old, %one : i32
        rflow.store @msg_count = %new : i32

        // log
        rflow.log "info" "received temperature" %val : i32

        // assert non-negative
        %zero = arith.constant 0 : i32
        %cond = arith.cmpi sge, %val, %zero : i32
        rflow.assert %cond, "temperature must be non-negative"

        // present: port-based
        %has_in = rflow.present %val : i32 -> i1

        // present: symbol-based
        %has_alert = rflow.present @alert : i1

        // set output
        rflow.set %fwd, %val : i32

        rflow.yield
    } {triggers = [@in], effects = [@forwarded]}

    // time queries — reaction produces elapsed time as SSA value,
    // used at reactor level to update state
    %elapsed = rflow.reaction @on_tick() -> i64 {
        %el = rflow.time elapsed logical : i64

        %lt        = rflow.time logical          : i64
        %pt        = rflow.time physical         : i64
        %ep        = rflow.time elapsed physical : i64
        %t, %micro = rflow.time tag              : i64, i32

        rflow.print %lt, %pt : i64, i64
        rflow.yield %el : i64
    } {triggers = [@tick]}

    // use %elapsed at reactor level: store it as state for later use
    rflow.store @msg_count = %elapsed : i64
}

// 
// Reactor 3: Main (top-level)
// Ops: reactor, instance, connection (plain + after=)
// 

rflow.reactor @Main() {
    %s_out = rflow.instance @sensor  of @Sensor ()        : () -> i32
    %m_out = rflow.instance @monitor of @Monitor(%s_out) : (i32) -> i32

    // plain connection
    rflow.connection @sensor::@out -> @monitor::@in

    // delayed connection
    rflow.connection @sensor::@out -> @monitor::@in after = 500000000
}