// ===================================================================
// LF-MLIR End-to-end testing — cover all 29 operations
// ===================================================================
// run: ./build/bin/lf-opt test/test_all_ops.mlir
// expect: Parse and output IR correctly,no errors
// ===================================================================
//
//  operation list:
//  [1]  lf.reactor          [16] lf.store
//  [2]  lf.instance         [17] lf.schedule
//  [3]  lf.input            [18] lf.present
//  [4]  lf.output           [19] lf.present_action
//  [5]  lf.connection       [20] lf.get_time
//  [6]  lf.delay            [21] lf.tag
//  [7]  lf.timer            [22] lf.elapsed_logical
//  [8]  lf.reaction         [23] lf.elapsed_physical
//  [9]  lf.return           [24] lf.print
//  [10] lf.state            [25] lf.assert
//  [11] lf.action           [26] lf.log
//  [12] lf.startup          [27] lf.cast
//  [13] lf.shutdown         [28] lf.request_stop
//  [14] lf.set              [29] lf.parameter
//  [15] lf.load
//
// ===================================================================

// -------------------------------------------------------------------
// Reactor 1: Claim testing – Syntax variations for various claim operations
// Cover: reactor[1], timer[7], startup[12], shutdown[13],
//        state[10], action[11], parameter[29], input[3], output[4]
// -------------------------------------------------------------------

lf.reactor @Declarations(%in1: i32, %in2: f64) -> (%out1: i32, %out2: f64) {

    // [7] TimerOp — Different time units
    lf.timer @t_sec(0, 1 sec)
    lf.timer @t_msec(100 msec, 500 msec)
    lf.timer @t_usec(0, 1000 usec)
    lf.timer @t_nsec(0, 1000000 nsec)
    lf.timer @t_oneshot(5 sec, 0)

    // [12] StartupOp
    lf.startup @init

    // [13] ShutdownOp
    lf.shutdown @cleanup

    // [10] StateOp — With/without initial values
    lf.state @counter : i32 = 0
    lf.state @value : f64 = 3.14
    lf.state @buffer : i32

    // [11] ActionOp — logical/physical, with/without load, with/without min_delay
    lf.action @notify logical
    lf.action @data_ready logical : i32
    lf.action @external physical : f64
    lf.action @delayed logical min_delay = 1000000000 : i32

    // [29] ParameterOp — with/without defaults
    lf.parameter @threshold : i32 = 100
    lf.parameter @name : i32

    // [3] InputOp, [4] OutputOp — Connection authentication
    lf.input @in1 : i32
    lf.input @in2 : f64
    lf.output @out1 : i32
    lf.output @out2 : f64

    // Simple reaction ensures reactor effectiveness
    lf.reaction @on_startup() {
        lf.return
    } {triggers = [@init]}
}

// -------------------------------------------------------------------
// Reactor 2: Sender — Output value and return mechanism
// Cover: reactor[1], timer[7], reaction[8], return[9] (with value)
// -------------------------------------------------------------------

lf.reactor @Sender() -> (%out: i32) {
    lf.timer @t(0, 1 sec)
    lf.output @out : i32

    // [8] ReactionOp + [9] ReturnOp — with return value
    lf.reaction @send() -> i32 {
        %c = arith.constant 42 : i32
        lf.return %c : i32
    } {triggers = [@t]}
}

// -------------------------------------------------------------------
// Reactor 3: Receiver — Status Operations, Time Queries, Print/Assert/Log
// Cover: reactor[1], state[10], timer[7], reaction[8],
//        load[15], store[16], print[24], log[26], assert[25],
//        cast[27], get_time[20], tag[21], elapsed_logical[22],
//        elapsed_physical[23], present[18], request_stop[28],
//        return[9] (without value)
// -------------------------------------------------------------------

lf.reactor @Receiver(%in: i32) {
    lf.state @count : i32 = 0
    lf.timer @t(0, 1 sec)
    lf.input @in : i32

    // Reaction 1: State read/write + printing + logging + type conversion
    lf.reaction @process(%val: i32) {
        // [15] LoadOp — reading state
        %old = lf.load @count : i32

        // arith operations for value manipulation
        %one = arith.constant 1 : i32
        %new = arith.addi %old, %one : i32

        // [16] StoreOp — writing state
        lf.store @count = %new : i32

        // [24] PrintOp — printing values
        lf.print %new : i32

        // [24] PrintOp — Formatted String
        lf.print "count = {}" %new : i32

        // [26] LogOp — log
        lf.log "info" "received value" %val : i32

        // [27] CastOp — Type conversion
        %f = lf.cast %val : i32 to f64

        // [25] AssertOp — assert state value is non-negative
        %zero = arith.constant 0 : i32
        %cond = arith.cmpi sge, %new, %zero : i32
        lf.assert %cond
        lf.assert %cond, "count must be non-negative"

        lf.return
    } {triggers = [@in]}

    // Reaction 2: Time query operation
    lf.reaction @check_time() {
        // [20] GetTimeOp — Logical time
        %lt = lf.get_time "logical" : i64

        // [20] GetTimeOp — Physical time
        %pt = lf.get_time "physical" : i64

        // [21] TagOp — get the tag
        %time, %micro = lf.tag : i64, i32

        // [22] ElapsedLogicalOp
        %el = lf.elapsed_logical : i64

        // [23] ElapsedPhysicalOp
        %ep = lf.elapsed_physical : i64

        lf.print %lt, %pt : i64, i64

        lf.return
    } {triggers = [@t]}

    // Reaction 3: PresentOp + RequestStopOp
    lf.reaction @check_present(%port: i32) {
        // [18] PresentOp — check if input port has value
        %has = lf.present %port : i32 -> i1

        // [28] RequestStopOp
        lf.request_stop

        lf.return
    } {triggers = [@in]}
}

// -------------------------------------------------------------------
// Reactor 4: Action testing — Scheduling and responding to actions
// Cover: reactor[1], action[11], timer[7], reaction[8],
//        schedule[17], present_action[19], load[15] (read action)
// -------------------------------------------------------------------

lf.reactor @ActionUser() {
    lf.action @a logical : i32
    lf.action @b physical
    lf.timer @t(0, 1 sec)

    // Reaction: schedule action with payload
    lf.reaction @trigger_action() {
        %val = arith.constant 99 : i32
        // [17] ScheduleOp — with value
        lf.schedule @a(%val : i32)
        // [17] ScheduleOp — with delay
        lf.schedule @a(%val : i32) delay = 1000000000
        // [17] ScheduleOp — without payload
        lf.schedule @b
        lf.return
    } {triggers = [@t]}

    // Reaction: Respond to action
    lf.reaction @handle_action() {
        // [19] PresentActionOp — Check if the action is triggered
        %has = lf.present_action @a : i1
        // [15] LoadOp — read action value
        %val = lf.load @a : i32
        lf.print %val : i32
        lf.return
    } {triggers = [@a]}
}

// -------------------------------------------------------------------
// Reactor 5: SetOp testing — Setting output values through reaction effects
// Cover: set[14]
// -------------------------------------------------------------------

lf.reactor @SetUser() -> (%out: i32) {
    lf.timer @t(0, 1 sec)
    lf.output @out : i32

    // SetOp through reaction block argument receives the output port as an effect
    lf.reaction @produce(%port: i32) {
        %c = arith.constant 7 : i32
        // [14] SetOp — set output value through effect argument
        lf.set %port, %c : i32
        lf.return
    } {triggers = [@t], effects = [@out]}
}

// -------------------------------------------------------------------
// Reactor 6: Multi-return value reaction
// Cover: reaction[8] Multi-return, return[9] Multi-return
// -------------------------------------------------------------------

lf.reactor @MultiOutput() -> (%a: i32, %b: f64) {
    lf.timer @t(0, 1 sec)
    lf.output @a : i32
    lf.output @b : f64

    lf.reaction @produce() -> (i32, f64) {
        %i = arith.constant 10 : i32
        %f = arith.constant 2.718 : f64
        lf.return %i, %f : i32, f64
    } {triggers = [@t]}
}

// -------------------------------------------------------------------
// Reactor 7: Main reactor — Connection and Instantiation
// Cover: reactor[1], instance[2], connection[5], delay[6]
// -------------------------------------------------------------------

lf.reactor @Main() {
    // [2] InstanceOp — different reactors with different ports
    %s_out = lf.instance @Sender as @sender() : () -> i32
    lf.instance @Receiver as @receiver(%s_out) : (i32) -> ()
    lf.instance @ActionUser as @action_user() : () -> ()

    // SetUser Instantiation
    %set_out = lf.instance @SetUser as @set_user() : () -> i32

    // MultiOutput Instantiation
    %mo_a, %mo_b = lf.instance @MultiOutput as @multi() : () -> (i32, f64)

    // [5] ConnectionOp — Inter-instance connection
    lf.connection @sender::@out -> @receiver::@in

    // [6] DelayOp — Delayed connection
    lf.delay @set_user::@out -> @receiver::@in after = 1000000000
}
