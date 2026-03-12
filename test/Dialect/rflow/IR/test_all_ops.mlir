// RUN: rflow-opt %s
// ===================================================================
// LF-MLIR End-to-end testing — cover all 29 operations
// ===================================================================
// run: ./build/bin/rflow-opt test/test_all_ops.mlir
// expect: Parse and output IR correctly,no errors
// ===================================================================
//
//  operation list:
//  [1]  rflow.reactor          [16] rflow.store
//  [2]  rflow.instance         [17] rflow.schedule
//  [3]  rflow.input            [18] rflow.present
//  [4]  rflow.output           [19] rflow.present_action
//  [5]  rflow.connection       [20] rflow.get_time
//  [6]  rflow.delay            [21] rflow.tag
//  [7]  rflow.timer            [22] rflow.elapsed_logical
//  [8]  rflow.reaction         [23] rflow.elapsed_physical
//  [9]  rflow.return           [24] rflow.print
//  [10] rflow.state            [25] rflow.assert
//  [11] rflow.action           [26] rflow.log
//  [12] rflow.startup          [27] rflow.cast
//  [13] rflow.shutdown         [28] rflow.request_stop
//  [14] rflow.set              [29] rflow.parameter
//  [15] rflow.load
//
// ===================================================================

// ===================================================================
// Reactor 1: Claim testing – Syntax variations for various claim operations
// Cover: reactor[1], timer[7], startup[12], shutdown[13],
//        state[10], action[11], parameter[29], input[3], output[4]
// ===================================================================

rflow.reactor @Declarations(%in1: i32, %in2: f64) -> (%out1: i32, %out2: f64) {

    // [7] TimerOp — Different time units
    rflow.timer @t_sec(0, 1 sec)
    rflow.timer @t_msec(100 msec, 500 msec)
    rflow.timer @t_usec(0, 1000 usec)
    rflow.timer @t_nsec(0, 1000000 nsec)
    rflow.timer @t_oneshot(5 sec, 0)

    // [12] StartupOp
    rflow.startup @init

    // [13] ShutdownOp
    rflow.shutdown @cleanup

    // [10] StateOp — With/without initial values
    rflow.state @counter : i32 = 0
    rflow.state @value : f64 = 3.14
    rflow.state @buffer : i32

    // [11] ActionOp — logical/physical, with/without load, with/without min_delay
    rflow.action @notify logical
    rflow.action @data_ready logical : i32
    rflow.action @external physical : f64
    rflow.action @delayed logical min_delay = 1000000000 : i32

    // [29] ParameterOp — with/without defaults
    rflow.parameter @threshold : i32 = 100
    rflow.parameter @name : i32

    // [3] InputOp, [4] OutputOp — Connection authentication
    rflow.input @in1 : i32
    rflow.input @in2 : f64
    rflow.output @out1 : i32
    rflow.output @out2 : f64

    // Simple reaction ensures reactor effectiveness
    rflow.reaction @on_startup() {
        rflow.return
    } {triggers = [@init]}
}

// ===================================================================
// Reactor 2: Sender — Output value and return mechanism
// Cover: reactor[1], timer[7], reaction[8], return[9] (with value)
// ===================================================================

rflow.reactor @Sender() -> (%out: i32) {
    rflow.timer @t(0, 1 sec)
    rflow.output @out : i32

    // [8] ReactionOp + [9] ReturnOp — with return value
    rflow.reaction @send() -> i32 {
        %c = arith.constant 42 : i32
        rflow.return %c : i32
    } {triggers = [@t]}
}

// ===================================================================
// Reactor 3: Receiver — Status Operations, Time Queries, Print/Assert/Log
// Cover: reactor[1], state[10], timer[7], reaction[8],
//        load[15], store[16], print[24], log[26], assert[25],
//        cast[27], get_time[20], tag[21], elapsed_logical[22],
//        elapsed_physical[23], present[18], request_stop[28],
//        return[9] (without value)
// ===================================================================

rflow.reactor @Receiver(%in: i32) {
    rflow.state @count : i32 = 0
    rflow.timer @t(0, 1 sec)
    rflow.input @in : i32

    // Reaction 1: State read/write + printing + logging + type conversion
    rflow.reaction @process(%val: i32) {
        // [15] LoadOp — reading state
        %old = rflow.load @count : i32

        // arith operations for value manipulation
        %one = arith.constant 1 : i32
        %new = arith.addi %old, %one : i32

        // [16] StoreOp — writing state
        rflow.store @count = %new : i32

        // [24] PrintOp — printing values
        rflow.print %new : i32

        // [24] PrintOp — Formatted String
        rflow.print "count = {}" %new : i32

        // [26] LogOp — log
        rflow.log "info" "received value" %val : i32

        // [27] CastOp — Type conversion
        %f = rflow.cast %val : i32 to f64

        // [25] AssertOp — assert state value is non-negative
        %zero = arith.constant 0 : i32
        %cond = arith.cmpi sge, %new, %zero : i32
        rflow.assert %cond
        rflow.assert %cond, "count must be non-negative"

        rflow.return
    } {triggers = [@in]}

    // Reaction 2: Time query operation
    rflow.reaction @check_time() {
        // [20] GetTimeOp — Logical time
        %lt = rflow.get_time "logical" : i64

        // [20] GetTimeOp — Physical time
        %pt = rflow.get_time "physical" : i64

        // [21] TagOp — get the tag
        %time, %micro = rflow.tag : i64, i32

        // [22] ElapsedLogicalOp
        %el = rflow.elapsed_logical : i64

        // [23] ElapsedPhysicalOp
        %ep = rflow.elapsed_physical : i64

        rflow.print %lt, %pt : i64, i64

        rflow.return
    } {triggers = [@t]}

    // Reaction 3: PresentOp + RequestStopOp
    rflow.reaction @check_present(%port: i32) {
        // [18] PresentOp — check if input port has value
        %has = rflow.present %port : i32 -> i1

        // [28] RequestStopOp
        rflow.request_stop

        rflow.return
    } {triggers = [@in]}
}

// ===================================================================
// Reactor 4: Action testing — Scheduling and responding to actions
// Cover: reactor[1], action[11], timer[7], reaction[8],
//        schedule[17], present_action[19], load[15] (read action)
// ===================================================================

rflow.reactor @ActionUser() {
    rflow.action @a logical : i32
    rflow.action @b physical
    rflow.timer @t(0, 1 sec)

    // Reaction: schedule action with payload
    rflow.reaction @trigger_action() {
        %val = arith.constant 99 : i32
        // [17] ScheduleOp — with value
        rflow.schedule @a(%val : i32)
        // [17] ScheduleOp — with delay
        rflow.schedule @a(%val : i32) delay = 1000000000
        // [17] ScheduleOp — without payload
        rflow.schedule @b
        rflow.return
    } {triggers = [@t]}

    // Reaction: Respond to action
    rflow.reaction @handle_action() {
        // [19] PresentActionOp — Check if the action is triggered
        %has = rflow.present_action @a : i1
        // [15] LoadOp — read action value
        %val = rflow.load @a : i32
        rflow.print %val : i32
        rflow.return
    } {triggers = [@a]}
}

// ===================================================================
// Reactor 5: SetOp testing — Setting output values through reaction effects
// Cover: set[14]
// ===================================================================

rflow.reactor @SetUser() -> (%out: i32) {
    rflow.timer @t(0, 1 sec)
    rflow.output @out : i32

    // SetOp through reaction block argument receives the output port as an effect
    rflow.reaction @produce(%port: i32) {
        %c = arith.constant 7 : i32
        // [14] SetOp — set output value through effect argument
        rflow.set %port, %c : i32
        rflow.return
    } {triggers = [@t], effects = [@out]}
}

// ===================================================================
// Reactor 6: Multi-return value reaction
// Cover: reaction[8] Multi-return, return[9] Multi-return
// ===================================================================

rflow.reactor @MultiOutput() -> (%a: i32, %b: f64) {
    rflow.timer @t(0, 1 sec)
    rflow.output @a : i32
    rflow.output @b : f64

    rflow.reaction @produce() -> (i32, f64) {
        %i = arith.constant 10 : i32
        %f = arith.constant 2.718 : f64
        rflow.return %i, %f : i32, f64
    } {triggers = [@t]}
}

// ===================================================================
// Reactor 7: Main reactor — Connection and Instantiation
// Cover: reactor[1], instance[2], connection[5], delay[6]
// ===================================================================

rflow.reactor @Main() {
    // [2] InstanceOp — different reactors with different ports
    %s_out = rflow.instance @Sender as @sender() : () -> i32
    rflow.instance @Receiver as @receiver(%s_out) : (i32) -> ()
    rflow.instance @ActionUser as @action_user() : () -> ()

    // SetUser Instantiation
    %set_out = rflow.instance @SetUser as @set_user() : () -> i32

    // MultiOutput Instantiation
    %mo_a, %mo_b = rflow.instance @MultiOutput as @multi() : () -> (i32, f64)

    // [5] ConnectionOp — Inter-instance connection
    rflow.connection @sender::@out -> @receiver::@in

    // [6] DelayOp — Delayed connection
    rflow.delay @set_user::@out -> @receiver::@in after = 1000000000
}
