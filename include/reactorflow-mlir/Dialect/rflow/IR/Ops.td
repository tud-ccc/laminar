#ifndef RFLOW_OPS_TD
#define RFLOW_OPS_TD

include "reactorflow-mlir/Dialect/rflow/Enums.td"
include "reactorflow-mlir/Dialect/rflow/IR/Attributes.td"
include "reactorflow-mlir/Dialect/rflow/IR/Dialect.td"
include "reactorflow-mlir/Dialect/rflow/IR/Types.td"

include "mlir/IR/OpBase.td"
include "mlir/IR/OpAsmInterface.td"
include "mlir/IR/SymbolInterfaces.td"
include "mlir/Interfaces/SideEffectInterfaces.td"

//===----------------------------------------------------------------------===//
// ReactorOp
//
// A reactor is the fundamental building block of the rflow dialect.
// It encapsulates state, triggers, actions, reactions, and sub-instances,
// and exposes a function-like signature of typed input/output ports.
//
// NOTE: ReactorOp is IsolatedFromAbove so that its body forms a clean
// compilation unit. Input and output ports are exposed as block arguments
// of the entry block, allowing reactions to read inputs and write outputs
// directly via SSA values.
//===----------------------------------------------------------------------===//

def Rflow_ReactorOp : Rflow_Op<"reactor", [
    Symbol,
    SymbolTable,
    IsolatedFromAbove,
    NoTerminator,
    DeclareOpInterfaceMethods<OpAsmOpInterface, ["getAsmBlockArgumentNames"]>
]> {
    let summary = "A reactor definition";

    let description = [{
        Defines a reactor with typed input and output ports. The body contains
        triggers, actions, state variables, reactions, and sub-instances.
        Input ports become block arguments of type `!rflow.input<T>` and
        output ports become block arguments of type `!rflow.output<T>`.

        Example:
```mlir
        rflow.reactor @Sender() -> (%out: !rflow.output<i32>) {
            rflow.trigger @t timer (0, 1 sec)
            %val = rflow.reaction @send() -> i32 {
                %c = arith.constant 42 : i32
                rflow.yield %c : i32
            } {triggers = [@t]}
            rflow.output %val to %out : i32 -> !rflow.output<i32>
        }
```
    }];

    let arguments = (ins
        SymbolNameAttr:$sym_name,
        TypeAttr:$function_type,
        ArrayAttr:$input_names,
        ArrayAttr:$output_names
    );

    let regions = (region AnyRegion:$body);

    let hasCustomAssemblyFormat = 1;
    let hasVerifier = 1;
    let hasCanonicalizer = 1;

    let extraClassDeclaration = [{
        /// Get the index of an input port by name, returns -1 if not found.
        int getInputIndex(llvm::StringRef name);

        /// Get the index of an output port by name, returns -1 if not found.
        int getOutputIndex(llvm::StringRef name);

        /// Get input types from the function type attribute.
        mlir::ArrayRef<mlir::Type> getInputTypes() {
            return mlir::cast<mlir::FunctionType>(getFunctionType()).getInputs();
        }

        /// Get output types from the function type attribute.
        mlir::ArrayRef<mlir::Type> getOutputTypes() {
            return mlir::cast<mlir::FunctionType>(getFunctionType()).getResults();
        }
    }];
}

//===----------------------------------------------------------------------===//
// InstanceOp
//
// Instantiates a named reactor inside another reactor body.
// The instance is given a local symbol name and is connected to the parent
// reactor via SSA values (inputs) and results (outputs).
//===----------------------------------------------------------------------===//

def Rflow_InstanceOp : Rflow_Op<"instance", [
    HasParent<"ReactorOp">
]> {
    let summary = "An instance of a reactor";

    let description = [{
        Creates an instance of a named reactor type inside a parent reactor.
        Inputs are passed as SSA operands; outputs are produced as SSA results.

        Syntax:
```mlir
        %out = rflow.instance @s of @Sender() : () -> i32
        rflow.instance @r of @Receiver(%in) : (i32) -> ()
        %a, %b = rflow.instance @proc of @Processor(%x, %y) : (i32, i32) -> (i32, i32)
```
    }];

    let arguments = (ins
        SymbolNameAttr:$sym_name,
        FlatSymbolRefAttr:$reactor_type,
        Variadic<AnyType>:$inputs
    );

    let results = (outs Variadic<AnyType>:$outputs);

    let hasCustomAssemblyFormat = 1;
    let hasVerifier = 1;
}

//===----------------------------------------------------------------------===//
// InputOp
//
// Reads the value carried by an input port block argument of type
// `!rflow.input<T>`, unwrapping it to the element type T.
// This op is used inside reaction bodies to consume incoming port values.
//===----------------------------------------------------------------------===//

def Rflow_InputOp : Rflow_Op<"input", []> {
    let summary = "Read a value from an input port";

    let description = [{
        Unwraps the value carried by an `!rflow.input<T>` block argument,
        producing an SSA value of type T.

        Syntax:
```mlir
        %val = rflow.input %in : !rflow.input<i32> -> i32
```
    }];

    let arguments = (ins AnyType:$port);
    let results = (outs AnyType:$value);

    let assemblyFormat = [{
        $port `:` type($port) `->` type($value) attr-dict
    }];

    let hasVerifier = 1;
}

//===----------------------------------------------------------------------===//
// OutputOp
//
// Writes an SSA value to an output port block argument of type
// `!rflow.output<T>`. This op is used at reactor scope (outside reactions)
// to route a reaction's result to an output port.
//===----------------------------------------------------------------------===//

def Rflow_OutputOp : Rflow_Op<"output", []> {
    let summary = "Write a value to an output port";

    let description = [{
        Routes an SSA value of type T to an `!rflow.output<T>` block argument,
        making it available on the reactor's output port.

        Syntax:
```mlir
        rflow.output %val to %out : i32 -> !rflow.output<i32>
```
    }];

    let arguments = (ins AnyType:$value, AnyType:$port);

    let assemblyFormat = [{
        $value `to` $port `:` type($value) `->` type($port) attr-dict
    }];

    let hasVerifier = 1;
}

//===----------------------------------------------------------------------===//
// ConnectionOp
//
// Declares a symbolic port-to-port connection between two reactor instances
// (or between an instance and the enclosing reactor's own ports).
// An optional `after` attribute specifies a logical delay in nanoseconds.
//===----------------------------------------------------------------------===//

def Rflow_ConnectionOp : Rflow_Op<"connection", []> {
    let summary = "Connect an output port to an input port";

    let description = [{
        Creates a symbolic connection from a source output port to a
        destination input port. Both ports are identified by nested symbol
        references of the form `@instance::@port`. An optional delay (in
        nanoseconds) can be specified with the `after` keyword.

        Example:
```mlir
        rflow.reactor @Main() {
            %s_out = rflow.instance @s of @Sender() : () -> i32
            rflow.instance @r of @Receiver(%s_out) : (i32) -> ()
            rflow.connection @s::@out -> @r::@in
            rflow.connection @s::@out -> @r::@in after = 1000000000
        }
```
    }];

    let arguments = (ins
        SymbolRefAttr:$source,
        SymbolRefAttr:$destination,
        OptionalAttr<I64Attr>:$after
    );

    let assemblyFormat = [{
        $source `->` $destination (`after` `=` $after^)? attr-dict
    }];

    let hasVerifier = 1;
}

//===----------------------------------------------------------------------===//
// TriggerOp
//
// Declares a named trigger inside a reactor. Three kinds are supported:
//   - startup:  fires once at the very first logical time step.
//   - timer:    fires periodically with a given offset and period.
//   - shutdown: fires once when the program is about to terminate.
//
// At most one startup and one shutdown trigger may exist per reactor.
//===----------------------------------------------------------------------===//

def Rflow_TriggerOp : Rflow_Op<"trigger", [
    Symbol,
    HasParent<"ReactorOp">
]> {
    let summary = "A reactor trigger: startup, timer, or shutdown";

    let description = [{
        Declares a trigger within a reactor. The `kind` attribute selects
        the trigger type. Timer triggers additionally carry an offset and
        a period, each paired with a time-unit attribute.

        Syntax:
```mlir
        rflow.trigger @init startup
        rflow.trigger @t timer (0, 1 sec)
        rflow.trigger @bye shutdown
```
    }];

    let arguments = (ins
        SymbolNameAttr:$sym_name,
        Rflow_TriggerKindAttr:$kind,
        OptionalAttr<I64Attr>:$offset,
        OptionalAttr<I64Attr>:$period,
        OptionalAttr<Rflow_TimeUnitAttr>:$offset_unit,
        OptionalAttr<Rflow_TimeUnitAttr>:$period_unit
    );

    let hasCustomAssemblyFormat = 1;
    let hasVerifier = 1;
}

//===----------------------------------------------------------------------===//
// ReactionOp
//
// Defines a named reaction inside a reactor. A reaction is triggered by a
// list of triggers (timers, actions, or input ports) and may optionally
// declare source ports it reads and effect ports or actions it writes.
//
// The reaction body is a region that may capture block arguments of the
// enclosing reactor (input/output ports, etc.). Results of the ReactionOp
// are SSA values that can be used at reactor scope (e.g., to feed OutputOp).
//===----------------------------------------------------------------------===//

def Rflow_ReactionOp : Rflow_Op<"reaction", [
    Symbol,
    IsolatedFromAbove,
    HasParent<"ReactorOp">
]> {
    let summary = "A reaction within a reactor";

    let description = [{
        Defines a reaction triggered by timers, actions, or input ports.
        The reaction body is terminated by `rflow.yield`. If the reaction
        produces values, they become SSA results usable at reactor scope.

        Syntax:
```mlir
        // Reaction producing an SSA value
        %val = rflow.reaction @send() -> i32 {
            %c = arith.constant 42 : i32
            rflow.yield %c : i32
        } {triggers = [@t]}

        // Reaction consuming an input port argument
        rflow.reaction @handle(%port: !rflow.input<i32>) {
            %v = rflow.input %port : !rflow.input<i32> -> i32
            rflow.print %v : i32
            rflow.yield
        } {triggers = [@in]}
```
    }];

    let arguments = (ins
        SymbolNameAttr:$sym_name,
        TypeAttr:$function_type,
        ArrayAttr:$triggers,
        OptionalAttr<ArrayAttr>:$sources,
        OptionalAttr<ArrayAttr>:$effects
    );

    let results = (outs Variadic<AnyType>:$outputs);
    let regions = (region AnyRegion:$body);

    let hasCustomAssemblyFormat = 1;
    let hasVerifier = 1;
}

//===----------------------------------------------------------------------===//
// StateOp
//
// Declares a named persistent state variable inside a reactor.
// State persists across reaction firings and can be read with `rflow.load`
// and written with `rflow.store`. An optional initial value can be provided.
//===----------------------------------------------------------------------===//

def Rflow_StateOp : Rflow_Op<"state", [
    Symbol,
    HasParent<"ReactorOp">
]> {
    let summary = "A state variable within a reactor";

    let description = [{
        Declares a typed state variable that persists across reactions.
        An optional initial value is specified after `=`.

        Syntax:
```mlir
        rflow.state @counter : i32 = 0
        rflow.state @data : i32
```
    }];

    let arguments = (ins
        SymbolNameAttr:$sym_name,
        TypeAttr:$type,
        OptionalAttr<AnyAttr>:$init
    );

    let hasCustomAssemblyFormat = 1;
    let hasCanonicalizer = 1;
}

//===----------------------------------------------------------------------===//
// ActionOp
//
// Declares a named action inside a reactor. Actions are either logical
// (scheduled relative to logical time) or physical (triggered by external
// events). An action may carry a typed payload and an optional minimum delay.
//===----------------------------------------------------------------------===//

def Rflow_ActionOp : Rflow_Op<"action", [
    Symbol,
    HasParent<"ReactorOp">
]> {
    let summary = "An action that can be scheduled";

    let description = [{
        Declares a logical or physical action. Actions are scheduled via
        `rflow.schedule` and can carry an optional typed payload. A minimum
        delay (in nanoseconds) can be enforced with `min_delay`.

        Syntax:
```mlir
        rflow.action @a logical : i32
        rflow.action @b physical
        rflow.action @c logical min_delay = 1000000000 : i32
```
    }];

    let arguments = (ins
        SymbolNameAttr:$sym_name,
        OptionalAttr<TypeAttr>:$type,
        StrAttr:$kind,
        OptionalAttr<I64Attr>:$min_delay
    );

    let hasCustomAssemblyFormat = 1;
    let hasVerifier = 1;
    let hasCanonicalizer = 1;
}

//===----------------------------------------------------------------------===//
// SetOp
//
// Writes a value to an output port that is passed as a block argument
// into a reaction body via the `effects` list. Unlike `rflow.output`,
// which operates at reactor scope, `rflow.set` operates inside a reaction.
//===----------------------------------------------------------------------===//

def Rflow_SetOp : Rflow_Op<"set", [AllTypesMatch<["port", "value"]>]> {
    let summary = "Set the value of an output port inside a reaction";

    let description = [{
        Writes a value to an output port block argument passed into the
        reaction via the `effects` attribute list.

        Example:
```mlir
        rflow.reaction @produce(%port: i32) {
            %c = arith.constant 7 : i32
            rflow.set %port, %c : i32
            rflow.yield
        } {triggers = [@t], effects = [@out]}
```
    }];

    let arguments = (ins AnyType:$port, AnyType:$value);

    let assemblyFormat = [{
        $port `,` $value `:` type($value) attr-dict
    }];

    let hasVerifier = 1;
}

//===----------------------------------------------------------------------===//
// LoadOp
//
// Reads the current value of a state variable or action by symbol reference.
// For input ports, use `rflow.input` on the block argument instead.
//===----------------------------------------------------------------------===//

def Rflow_LoadOp : Rflow_Op<"load", []> {
    let summary = "Load the value of a state variable or action";

    let description = [{
        Reads the current value from a named state variable or action.

        Example:
```mlir
        %val = rflow.load @count : i32
        %act = rflow.load @a : i32
```
    }];

    let arguments = (ins FlatSymbolRefAttr:$ref);
    let results = (outs AnyType:$result);

    let assemblyFormat = [{
        $ref `:` type($result) attr-dict
    }];

    let hasVerifier = 1;
}

//===----------------------------------------------------------------------===//
// StoreOp
//
// Writes a value to a named state variable. Only state variables can be
// written; actions are written implicitly when scheduled.
//===----------------------------------------------------------------------===//

def Rflow_StoreOp : Rflow_Op<"store", []> {
    let summary = "Store a value to a state variable";

    let description = [{
        Writes an SSA value to a named state variable.

        Example:
```mlir
        rflow.store @count = %new : i32
```
    }];

    let arguments = (ins FlatSymbolRefAttr:$ref, AnyType:$value);

    let assemblyFormat = [{
        $ref `=` $value `:` type($value) attr-dict
    }];

    let hasVerifier = 1;
}

//===----------------------------------------------------------------------===//
// ScheduleOp
//
// Schedules a logical or physical action for a future logical time.
// An optional payload value and an optional delay (in nanoseconds) may
// be specified.
//===----------------------------------------------------------------------===//

def Rflow_ScheduleOp : Rflow_Op<"schedule", []> {
    let summary = "Schedule an action for a future logical time";

    let description = [{
        Schedules the named action, optionally with a payload value and/or
        a delay in nanoseconds relative to the current logical time.

        Syntax:
```mlir
        rflow.schedule @a
        rflow.schedule @a(%val : i32)
        rflow.schedule @a(%val : i32) delay = 1000000000
```
    }];

    let arguments = (ins
        FlatSymbolRefAttr:$action,
        Optional<AnyType>:$value,
        OptionalAttr<I64Attr>:$delay
    );

    let assemblyFormat = [{
        $action (`(` $value^ `:` type($value) `)`)? (`delay` `=` $delay^)? attr-dict
    }];

    let hasVerifier = 1;
}

//===----------------------------------------------------------------------===//
// YieldOp
//
// Terminates a reaction body and optionally yields SSA values back to the
// enclosing ReactorOp as the reaction's results.
//===----------------------------------------------------------------------===//

def Rflow_YieldOp : Rflow_Op<"yield", [Terminator]> {
    let summary = "Yield values from a reaction body";

    let description = [{
        Terminates a reaction region. Operands become the SSA results of
        the enclosing `rflow.reaction` op, which can then be used at
        reactor scope.

        Syntax:
```mlir
        rflow.yield
        rflow.yield %val : i32
        rflow.yield %a, %b : i32, f64
```
    }];

    let arguments = (ins Variadic<AnyType>:$operands);

    let assemblyFormat = [{
        attr-dict ($operands^ `:` type($operands))?
    }];

    let hasVerifier = 1;
}

//===----------------------------------------------------------------------===//
// ParameterOp
//
// Declares a named compile-time parameter for a reactor. Parameters are
// similar to constants but are part of the reactor's interface and can be
// overridden at instantiation time in future lowering passes.
//===----------------------------------------------------------------------===//

def Rflow_ParameterOp : Rflow_Op<"parameter", [Symbol]> {
    let summary = "Declare a reactor parameter";

    let description = [{
        Declares a typed, optionally defaulted parameter for the enclosing
        reactor. Parameters are visible as symbols within the reactor body.

        Syntax:
```mlir
        rflow.parameter @limit : i32 = 100 : i32
        rflow.parameter @name : i32
```
    }];

    let arguments = (ins
        SymbolNameAttr:$sym_name,
        TypeAttr:$type,
        OptionalAttr<AnyAttr>:$default_value
    );

    let assemblyFormat = [{
        $sym_name `:` $type (`=` $default_value^)? attr-dict
    }];
}

//===----------------------------------------------------------------------===//
// TimeOp
//
// Unified time query operation. Replaces the former GetTimeOp, ElapsedOp,
// and TagOp with a single op whose behaviour is selected by a keyword.
//===----------------------------------------------------------------------===//

def Rflow_TimeOp : Rflow_Op<"time", []> {
    let summary = "Query logical time, physical time, elapsed time, or tag";

    let description = [{
        Queries the current time in one of five modes selected by keywords:
          - `logical`          : current logical time (i64, nanoseconds)
          - `physical`         : current physical time (i64, nanoseconds)
          - `elapsed logical`  : elapsed logical time since startup (i64)
          - `elapsed physical` : elapsed physical time since startup (i64)
          - `tag`              : current tag as (time: i64, microstep: i32)

        Syntax:
```mlir
        %t      = rflow.time logical : i64
        %t      = rflow.time physical : i64
        %t      = rflow.time elapsed logical : i64
        %t      = rflow.time elapsed physical : i64
        %t, %m  = rflow.time tag : i64, i32
```
    }];

    let arguments = (ins StrAttr:$kind);

    let results = (outs I64:$time, Optional<I32>:$microstep);

    let hasCustomAssemblyFormat = 1;
}

//===----------------------------------------------------------------------===//
// PrintOp
//
// Prints one or more SSA values to stdout for debugging. An optional
// format string may be supplied.
//===----------------------------------------------------------------------===//

def Rflow_PrintOp : Rflow_Op<"print", []> {
    let summary = "Print one or more values for debugging";

    let description = [{
        Prints the given SSA values to standard output. An optional format
        string controls the output layout.

        Syntax:
```mlir
        rflow.print %val : i32
        rflow.print "count = {}" %val : i32
```
    }];

    let arguments = (ins
        Variadic<AnyType>:$values,
        OptionalAttr<StrAttr>:$format
    );

    let assemblyFormat = [{
        ($format^)? ($values^ `:` type($values))? attr-dict
    }];
}

//===----------------------------------------------------------------------===//
// AssertOp
//
// Asserts that a boolean condition holds at runtime. An optional message
// string is reported if the assertion fails.
//===----------------------------------------------------------------------===//

def Rflow_AssertOp : Rflow_Op<"assert", []> {
    let summary = "Assert a condition is true at runtime";

    let description = [{
        Emits a runtime assertion. If `condition` is false and a `message`
        attribute is present, the message is reported before aborting.

        Syntax:
```mlir
        rflow.assert %cond
        rflow.assert %cond, "value must be non-negative"
```
    }];

    let arguments = (ins I1:$condition, OptionalAttr<StrAttr>:$message);

    let assemblyFormat = [{
        $condition (`,` $message^)? attr-dict
    }];
}

//===----------------------------------------------------------------------===//
// LogOp
//
// Emits a structured log message with a severity level string, a message
// string, and optional SSA values to be formatted into the message.
//===----------------------------------------------------------------------===//

def Rflow_LogOp : Rflow_Op<"log", []> {
    let summary = "Log a message with a severity level";

    let description = [{
        Emits a log entry with the given `level` (e.g., "info", "warn",
        "error"), a format string, and optional argument values.

        Syntax:
```mlir
        rflow.log "info" "received value" %val : i32
```
    }];

    let arguments = (ins
        StrAttr:$level,
        StrAttr:$message,
        Variadic<AnyType>:$values
    );

    let assemblyFormat = [{
        $level $message ($values^ `:` type($values))? attr-dict
    }];

    let hasVerifier = 1;
}

//===----------------------------------------------------------------------===//
// PresentOp
//
// Checks whether a port or action currently carries a value.
// Two forms are supported:
//   - Value-based: the operand is an SSA port value.
//   - Symbol-based: the operand is a flat symbol reference to an action.
//===----------------------------------------------------------------------===//

def Rflow_PresentOp : Rflow_Op<"present", []> {
    let summary = "Check if a port or action has a value";

    let description = [{
        Returns i1 true if the given port or action has a value present
        at the current logical time.

        Syntax:
```mlir
        %has = rflow.present %port : i32 -> i1
        %has = rflow.present @a : i1
```
    }];

    let arguments = (ins
        Optional<AnyType>:$port,
        OptionalAttr<FlatSymbolRefAttr>:$action
    );

    let results = (outs I1:$result);

    let hasCustomAssemblyFormat = 1;
    let hasVerifier = 1;
}

//===----------------------------------------------------------------------===//
// CastOp
//
// Type-casts an SSA value to a different type. This is a pure op with no
// side effects. Lowering passes are responsible for generating the actual
// conversion instructions.
//===----------------------------------------------------------------------===//

def Rflow_CastOp : Rflow_Op<"cast", [Pure]> {
    let summary = "Cast a value to a different type";

    let description = [{
        Reinterprets an SSA value as a different type. The op is pure and
        carries no runtime semantics at the rflow dialect level.

        Syntax:
```mlir
        %f = rflow.cast %i : i32 to f64
```
    }];

    let arguments = (ins AnyType:$input);
    let results = (outs AnyType:$result);

    let assemblyFormat = [{
        $input `:` type($input) `to` type($result) attr-dict
    }];
}

//===----------------------------------------------------------------------===//
// RequestStopOp
//
// Signals the Lingua Franca runtime to initiate an orderly shutdown after
// the current tag has been fully processed.
//===----------------------------------------------------------------------===//

def Rflow_RequestStopOp : Rflow_Op<"request_stop", []> {
    let summary = "Request the runtime to stop execution";

    let description = [{
        Asks the runtime to stop the program after finishing the current
        logical time step. Any shutdown triggers will still fire.

        Syntax:
```mlir
        rflow.request_stop
```
    }];

    let arguments = (ins);

    let assemblyFormat = [{ attr-dict }];
}

#endif
