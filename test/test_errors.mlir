// ===================================================================
// LF-MLIR Error Reporting Test Suite
// ===================================================================
// Each test is written in a separate section. Uncomment one at a time
// to test.
// Run: ./build/bin/lf-opt test/test_errors.mlir
//
// Expected: Each error test should produce a clear error message.
// ===================================================================

// ==== TEST 1: ReturnOp — return value count mismatch ====
// Expected error: returns 0 values but reaction '@send' expects 1 return values
//
// lf.reactor @TestReturn1() {
//     lf.timer @t(0, 1 sec)
//     lf.reaction @send() -> i32 {
//         lf.return
//     } {triggers = [@t]}
// }

// ==== TEST 2: ReturnOp — return value type mismatch ====
// Expected error: return value #0 type mismatch: got f32 but reaction '@send' expects i32
//
// lf.reactor @TestReturn2() {
//     lf.timer @t(0, 1 sec)
//     lf.reaction @send() -> i32 {
//         %c = arith.constant 3.14 : f32
//         lf.return %c : f32
//     } {triggers = [@t]}
// }

// ==== TEST 3: ReturnOp — extra return values ====
// Expected error: returns 1 values but reaction '@handle' expects 0 return values
//
// lf.reactor @TestReturn3() {
//     lf.timer @t(0, 1 sec)
//     lf.reaction @handle() {
//         %c = arith.constant 42 : i32
//         lf.return %c : i32
//     } {triggers = [@t]}
// }

// ==== TEST 4: TimerOp — negative offset ====
// Expected error: timer offset cannot be negative, got -1
//
// lf.reactor @TestTimer1() {
//     lf.timer @t(-1 sec, 1 sec)
// }

// ==== TEST 5: TimerOp — negative period ====
// Expected error: timer period cannot be negative, got -5
//
// lf.reactor @TestTimer2() {
//     lf.timer @t(0, -5 sec)
// }

// ==== TEST 6: SetOp — used outside a reaction ====
// Note: This test may require manual IR construction, as the parser
// may not be able to parse it correctly.
// Expected error: 'lf.set' can only be used inside a reaction body

// ==== TEST 7: StartupOp — duplicate startup ====
// Expected error: has multiple startup triggers (at most one allowed)
//
// lf.reactor @TestStartup() {
//     lf.startup @init1
//     lf.startup @init2
// }

// ==== TEST 8: ShutdownOp — duplicate shutdown ====
// Expected error: has multiple shutdown triggers (at most one allowed)
//
// lf.reactor @TestShutdown() {
//     lf.shutdown @cleanup1
//     lf.shutdown @cleanup2
// }

// ==== TEST 9: DelayOp — negative delay ====
// Expected error: delay 'after' value cannot be negative
//
// (Requires constructing IR that uses lf.delay)

// ==== TEST 10: Existing verifier — ReactionOp empty triggers ====
// Expected error: must have at least one trigger
//
// lf.reactor @TestReaction() {
//     lf.reaction @bad() {
//         lf.return
//     } {triggers = []}
// }

// ===================================================================
// Valid code — should pass without errors
// ===================================================================

lf.reactor @Sender() -> (%out: i32) {
    lf.timer @t(0, 1 sec)
    lf.startup @init
    
    lf.reaction @send() -> i32 {
        %c = arith.constant 42 : i32
        lf.return %c : i32
    } {triggers = [@t]}
}

lf.reactor @Receiver(%in: i32) {
    lf.timer @t(0, 1 sec)
    lf.state @count : i32 = 0
    lf.shutdown @cleanup
    
    lf.reaction @handle(%val: i32) {
        lf.return
    } {triggers = [@in]}
}

lf.reactor @Main() {
    %out = lf.instance @Sender as @s() : () -> i32
    lf.instance @Receiver as @r(%out) : (i32) -> ()
    lf.connection @s::@out -> @r::@in
}
