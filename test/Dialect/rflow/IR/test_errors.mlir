// RUN: rflow-opt %s
// ===================================================================
// LF-MLIR Error Reporting Test Suite
// ===================================================================
// Each test is written in a separate section. Uncomment one at a time
// to test.
// Run: ./build/bin/rflow-opt test/test_errors.mlir
//
// Expected: Each error test should produce a clear error message.
// ===================================================================

// ==== TEST 1: ReturnOp — return value count mismatch ====
// Expected error: returns 0 values but reaction '@send' expects 1 return values
//
// rflow.reactor @TestReturn1() {
//     rflow.trigger @t timer (0, 1 sec)
//     rflow.reaction @send() -> i32 {
//         rflow.return
//     } {triggers = [@t]}
// }

// ==== TEST 2: ReturnOp — return value type mismatch ====
// Expected error: return value #0 type mismatch: got f32 but reaction '@send' expects i32
//
// rflow.reactor @TestReturn2() {
//     rflow.trigger @t timer (0, 1 sec)
//     rflow.reaction @send() -> i32 {
//         %c = arith.constant 3.14 : f32
//         rflow.return %c : f32
//     } {triggers = [@t]}
// }

// ==== TEST 3: ReturnOp — extra return values ====
// Expected error: returns 1 values but reaction '@handle' expects 0 return values
//
// rflow.reactor @TestReturn3() {
//     rflow.trigger @t timer (0, 1 sec)
//     rflow.reaction @handle() {
//         %c = arith.constant 42 : i32
//         rflow.return %c : i32
//     } {triggers = [@t]}
// }

// ==== TEST 4: TimerOp — negative offset ====
// Expected error: timer offset cannot be negative, got -1
//
// rflow.reactor @TestTimer1() {
//     rflow.trigger @t timer (-1 sec, 1 sec)
// }

// ==== TEST 5: TimerOp — negative period ====
// Expected error: timer period cannot be negative, got -5
//
// rflow.reactor @TestTimer2() {
//     rflow.trigger @t timer (0, -5 sec)
// }

// ==== TEST 6: SetOp — used outside a reaction ====
// Note: This test may require manual IR construction, as the parser
// may not be able to parse it correctly.
// Expected error: 'rflow.set' can only be used inside a reaction body

// ==== TEST 7: StartupOp — duplicate startup ====
// Expected error: has multiple startup triggers (at most one allowed)
//
// rflow.reactor @TestStartup() {
//     rflow.trigger @init1 startup
//     rflow.trigger @init2 startup
// }

// ==== TEST 8: ShutdownOp — duplicate shutdown ====
// Expected error: has multiple shutdown triggers (at most one allowed)
//
// rflow.reactor @TestShutdown() {
//     rflow.trigger @cleanup1 shutdown
//     rflow.trigger @cleanup2 shutdown
// }

// ==== TEST 9: DelayOp — negative delay ====
// Expected error: delay 'after' value cannot be negative
//
// (Requires constructing IR that uses rflow.delay)

// ==== TEST 10: Existing verifier — ReactionOp empty triggers ====
// Expected error: must have at least one trigger
//
// rflow.reactor @TestReaction() {
//     rflow.reaction @bad() {
//         rflow.return
//     } {triggers = []}
// }

// ===================================================================
// Valid code — should pass without errors
// ===================================================================

rflow.reactor @Sender() -> (%out: i32) {
    rflow.trigger @t timer (0, 1 sec)
    rflow.trigger @init startup
    
    rflow.reaction @send() -> i32 {
        %c = arith.constant 42 : i32
        rflow.return %c : i32
    } {triggers = [@t]}
}

rflow.reactor @Receiver(%in: i32) {
    rflow.trigger @t timer (0, 1 sec)
    rflow.state @count : i32 = 0
    rflow.trigger @cleanup shutdown
    
    rflow.reaction @handle(%val: i32) {
        rflow.return
    } {triggers = [@in]}
}

rflow.reactor @Main() {
    %out = rflow.instance @Sender as @s() : () -> i32
    rflow.instance @Receiver as @r(%out) : (i32) -> ()
    rflow.connection @s::@out -> @r::@in
}
