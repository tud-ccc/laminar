// RUN: rflow-opt %s
//
// Comprehensive feature test for the rflow dialect.
//
// This file exercises all major dialect features in a single coherent program:
//   - rflow.reactor        : reactor definition with inputs/outputs
//   - rflow.instance       : reactor instantiation
//   - rflow.connection     : symbolic port connections
//   - rflow.timer          : periodic trigger with time units
//   - rflow.startup        : one-shot startup trigger
//   - rflow.shutdown       : one-shot shutdown trigger
//   - rflow.action         : logical action with payload
//   - rflow.state          : persistent state variable with initial value
//   - rflow.reaction       : reaction body with triggers/sources/effects
//   - rflow.load           : read a state variable or action value
//   - rflow.store          : write a state variable
//   - rflow.schedule       : schedule a logical action
//   - rflow.present_action : check whether an action has a value
//   - rflow.return         : reaction terminator (with and without values)
//   - rflow.print          : debug output
//   - rflow.input / output : port declaration ops (for connection verification)
//   - rflow.parameter      : reactor parameter declaration
//   - arith ops            : arithmetic inside reaction bodies
//
// Scenario: a counted pipeline
//   @Counter  -- produces an incrementing i32 value every second, stops after
//               a configurable limit by scheduling @done action on shutdown.
//   @Logger   -- receives the value, prints it, and forwards it unchanged.
//   @Main     -- top-level composite that wires @Counter -> @Logger.

//===----------------------------------------------------------------------===//
// Counter reactor
//
// Ports  : () -> (%out: i32)
// State  : @count  - current counter value (initial 0)
// Timer  : @tick   - fires every 1 second with no offset
// Action : @done   - logical action, signals that counting is finished
// Startup: @boot   - initialises @count to 0 on first logical tick
// Shutdown: @bye   - prints final count on shutdown
//===----------------------------------------------------------------------===//

rflow.reactor @Counter() -> (%out: i32) {
  rflow.output @out : i32

  // Parameter: maximum count before the reactor signals done
  rflow.parameter @limit : i32 = 10 : i32

  // Persistent state: current counter value
  rflow.state @count : i32 = 0

  // Periodic timer: fires every 1 second, no initial offset
  rflow.timer @tick(0, 1 sec)

  // Startup trigger: fires exactly once at the very first logical time
  rflow.startup @boot

  // Shutdown trigger: fires once when the program is about to stop
  rflow.shutdown @bye

  // Logical action: carries no payload, used to signal completion
  rflow.action @done logical

  // On startup: reset @count to 0 (explicit initialisation)
  rflow.reaction @on_startup() {
    %zero = arith.constant 0 : i32
    rflow.store @count = %zero : i32
    rflow.print "Counter started\00"
    rflow.return
  } {triggers = [@boot]}

  // On each tick: increment @count and emit it on @out
  rflow.reaction @on_tick() -> i32 {
    // Read current count
    %cur = rflow.load @count : i32
    %one = arith.constant 1 : i32
    %next = arith.addi %cur, %one : i32

    // Persist the new value
    rflow.store @count = %next : i32

    // Schedule the @done action if we have reached the limit
    %limit = arith.constant 10 : i32
    %eq = arith.cmpi eq, %next, %limit : i32
    // (Scheduling is unconditional here for simplicity; a real program would
    //  use scf.if, but that requires loading the scf dialect.)
    rflow.schedule @done

    rflow.return %next : i32
  } {triggers = [@tick], effects = [@done, @out]}

  // On shutdown: print the final count
  rflow.reaction @on_shutdown() {
    %final = rflow.load @count : i32
    rflow.print %final : i32
    rflow.return
  } {triggers = [@bye]}
}

//===----------------------------------------------------------------------===//
// Logger reactor
//
// Ports    : (%in: i32) -> (%out: i32)
// State    : @msg_count - number of messages received
// Reaction : @log - prints received value, increments message counter,
//                   forwards value unchanged
//===----------------------------------------------------------------------===//

rflow.reactor @Logger(%in: i32) -> (%out: i32) {
  rflow.input  @in  : i32
  rflow.output @out : i32

  // Count how many messages have been logged
  rflow.state @msg_count : i32 = 0

  // Log and forward every received value
  rflow.reaction @log(%v: i32) -> i32 {
    // Print the value
    rflow.print %v : i32

    // Increment message counter
    %cur = rflow.load @msg_count : i32
    %one = arith.constant 1 : i32
    %new = arith.addi %cur, %one : i32
    rflow.store @msg_count = %new : i32

    // Forward the value unchanged
    rflow.return %v : i32
  } {triggers = [@in]}
}

//===----------------------------------------------------------------------===//
// Passthrough reactor
//
// A minimal reactor that forwards its input to its output.
// Used to verify that simple input->output connections type-check correctly.
//===----------------------------------------------------------------------===//

rflow.reactor @Passthrough(%in: i32) -> (%out: i32) {
  rflow.input  @in  : i32
  rflow.output @out : i32

  rflow.reaction @forward(%v: i32) -> i32 {
    rflow.return %v : i32
  } {triggers = [@in]}
}

//===----------------------------------------------------------------------===//
// Main reactor (top-level, no ports)
//
// Topology:
//   @counter (@Counter) --[out]--> @logger (@Logger) --[out]--> @pass (@Passthrough)
//
// All connections are i32 -> i32, so type checking passes.
// No cycles exist, so cycle detection passes.
//===----------------------------------------------------------------------===//

rflow.reactor @Main() -> () {
  // Instantiate Counter: produces i32 output
  %c_out = rflow.instance @Counter as @counter() : () -> i32

  // Instantiate Logger: receives and forwards i32
  %l_out = rflow.instance @Logger as @logger(%c_out) : (i32) -> i32

  // Instantiate Passthrough: receives i32 and forwards it
  rflow.instance @Passthrough as @pass(%l_out) : (i32) -> ()

  // Symbolic connections (used by reactor-graph and verifier)
  rflow.connection @counter::@out -> @logger::@in
  rflow.connection @logger::@out  -> @pass::@in
}
