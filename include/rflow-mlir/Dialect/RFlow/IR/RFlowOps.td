#ifndef RFLOW_OPS_TD
#define RFLOW_OPS_TD

include "rflow-mlir/Dialect/RFlow/RFlowEnums.td"
include "rflow-mlir/Dialect/RFlow/IR/RFlowAttributes.td"
include "rflow-mlir/Dialect/RFlow/IR/RFlowBase.td"
include "rflow-mlir/Dialect/RFlow/IR/RFlowTypes.td"

include "mlir/IR/OpBase.td"
include "mlir/IR/BuiltinAttributes.td"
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

def RFlow_ReactorOp : RFlow_Op<"reactor", [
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
        "rflow.reactor"() ({
          ^bb0(%out: !rflow.output<i32> loc("out")):
            %t = rflow.timer (0, 1000000000) : !rflow.timer loc("t")
            "rflow.reaction"() ({
              ^bb0(%t_arg: !rflow.timer, %out_arg: !rflow.output<i32>):
                %c = arith.constant 42 : i32
                rflow.store %out_arg, %c : !rflow.output<i32>, i32
            }) {function_type = (!rflow.timer) -> (!rflow.output<i32>),
                sources = ["t"], observers = [], effects = ["out"],
                sym_name = "send"} : () -> ()
        }) {function_type = () -> (!rflow.output<i32>),
            input_names = [], output_names = ["out"], sym_name = "Sender"} : () -> ()
```
    }];

    let arguments = (ins
        SymbolNameAttr:$sym_name,
        TypeAttrOf<FunctionType>:$function_type,
        ArrayAttr:$input_names,
        ArrayAttr:$output_names,
        TypeArrayAttr:$parametertypes,
        ArrayAttr:$parameter_names,
        UnitAttr:$is_main,
        UnitAttr:$is_federate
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

        /// Information about a single port: its block argument, name, and type.
        struct PortInfo {
            mlir::BlockArgument arg;
            llvm::StringRef name;
            mlir::Type type;
        };
        /// Collect all input ports (block arg + name + type).
        llvm::SmallVector<PortInfo> getInputPorts();
        /// Collect all output ports (block arg + name + type).
        llvm::SmallVector<PortInfo> getOutputPorts();
    }];
}

//===----------------------------------------------------------------------===//
// DeploymentOp
//
// A top-level deployment that instantiates reactors and connects them.
// Replaces the main/federate marker on ReactorOp.
//===----------------------------------------------------------------------===//

def RFlow_DeploymentOp : RFlow_Op<"deployment", [
    Symbol,
    SymbolTable,
    IsolatedFromAbove,
    NoTerminator
]> {
    let summary = "A top-level deployment of reactor instances";

    let description = [{
        Declares a top-level deployment that instantiates reactors and
        connects them. Unlike ReactorOp, DeploymentOp has no input/output
        ports — it is the entry point of the program.

        Syntax:
```mlir
        rflow.deployment @Main {
            %ping = rflow.instance @Ping() loc("ping")
            %pong = rflow.instance @Pong() loc("pong")
            rflow.connect @ping output(0) -> @pong input(0) : i64
        }
```
    }];

    let arguments = (ins
        SymbolNameAttr:$sym_name,
        OptionalAttr<StrAttr>:$platform,
        OptionalAttr<BoolAttr>:$fast,
        OptionalAttr<BoolAttr>:$keepalive,
        OptionalAttr<I64Attr>:$timeout,
        OptionalAttr<StrAttr>:$build_type
    );

    let regions = (region AnyRegion:$body);

    let hasCustomAssemblyFormat = 1;
    let hasVerifier = 1;
}

//===----------------------------------------------------------------------===//
// PreambleOp
//
// Target-specific preamble code emitted before generated reactor code.
// Preambles are named module-level declarations. Reactors reference them with
// preamble_include operations.
//===----------------------------------------------------------------------===//


def RFlow_PreambleOp : RFlow_Op<"preamble", [
    Symbol
]> {
    let summary = "Target-specific preamble code";

    let description = [{
        Declares a named target-specific code snippet that can be included by
        reactors. Preambles are declared at module scope and referenced from
        reactors with preamble_include.

        Syntax:
```mlir
        rflow.preamble @FilePreamble emit = source "static int test2 = 32;\0A" {origin = "Preamble2.lf"}
        rflow.reactor @Example {
          rflow.preamble_include @FilePreamble
        }
```
    }];

    let arguments = (ins
        SymbolNameAttr:$sym_name,
        RFlow_PreambleEmitAttr:$emit,
        StrAttr:$code
    );

    let hasCustomAssemblyFormat = 1;

    let hasVerifier = 1;
}

//===----------------------------------------------------------------------===//
// PreambleIncludeOp
//
// Includes a named module-level preamble in a reactor.
//===----------------------------------------------------------------------===//

def RFlow_PreambleIncludeOp : RFlow_Op<"preamble_include", [
    HasParent<"ReactorOp">
]> {
    let summary = "Include a named preamble in a reactor";

    let description = [{
        References a named preamble declaration from inside a reactor. The
        reference is symbolic because the include points to another operation,
        rather than naming the include operation itself.

        Syntax:
```mlir
        rflow.preamble_include @FilePreamble
```
    }];

    let arguments = (ins
        FlatSymbolRefAttr:$preamble
    );

    let assemblyFormat = [{
        $preamble attr-dict
    }];

    let hasVerifier = 1;
}

//===----------------------------------------------------------------------===//
// InstanceOp
//
// Instantiates a named reactor inside another reactor body.
// The instance is given a local symbol name and is connected to the parent
// reactor via SSA values (inputs) and results (outputs).
//===----------------------------------------------------------------------===//

def RFlow_InstanceOp : RFlow_Op<"instance", [
    ParentOneOf<["ReactorOp", "DeploymentOp"]>
]> {
    let summary = "An instance of a reactor";

    let description = [{
        Creates an instance of a named reactor type inside a parent reactor.
        Connections between instances are declared via `rflow.connect`.

        Syntax:
```mlir
        %sender = rflow.instance @Sender() loc("sender")
        %receiver = rflow.instance @Receiver() loc("receiver")
```
    }];

    let arguments = (ins
        FlatSymbolRefAttr:$reactor_type,
        Variadic<AnyType>:$arguments,
        OptionalAttr<StrAttr>:$platform,
        OptionalAttr<StrAttr>:$logging,
        OptionalAttr<StrAttr>:$joining_policy,
        OptionalAttr<StrAttr>:$interface_tcp,
        OptionalAttr<StrAttr>:$interface_uart,
        OptionalAttr<StrAttr>:$interface_coap,
        OptionalAttr<I64Attr>:$interface_s4noc,
        OptionalAttr<StrAttr>:$interface_custom
    );

    let results = (outs
        RFlow_InstanceType:$result
    );
    let assemblyFormat = "$reactor_type `(` $arguments `)` attr-dict `:` functional-type($arguments, results)";

    //let hasCustomAssemblyFormat = 1;
    //let hasVerifier = 1;
}


//===----------------------------------------------------------------------===//
// ConnectionOp
//
// Declares a symbolic port-to-port connection between two reactor instances
// (or between an instance and the enclosing reactor's own ports).
// An optional `after` attribute specifies a logical delay in nanoseconds.
//===----------------------------------------------------------------------===//

def RFlow_ConnectOp : RFlow_Op<"connect", []> {
    let summary = "Connect an output port to an input port";

    let description = [{
        Connects an output port of one instance to an input port of another.
        Port indices are specified as string literals.

        Syntax:
```mlir
        rflow.connect(%sender:output(0), %receiver:input(0))
        rflow.connect(%sender:output(0), %receiver:input(0)) after = 1000000000
```
    }];

    let arguments = (ins
        RFlow_InstanceType:$source,
        RFlow_InstanceType:$dest,
        FlatSymbolRefAttr:$source_instance,
        I64Attr:$source_port,
        FlatSymbolRefAttr:$dest_instance,
        I64Attr:$dest_port,
        OptionalAttr<I64Attr>:$after,
        OptionalAttr<I64Attr>:$buffer,
        OptionalAttr<I64Attr>:$maxwait,
        OptionalAttr<StrAttr>:$link_left,
        OptionalAttr<StrAttr>:$link_right
    );

    let hasCustomAssemblyFormat = 1;
    let hasVerifier = 1;
}

//===----------------------------------------------------------------------===//
// StartupOp
//
// Produces an SSA value of type `!rflow.trigger` representing the startup
// trigger. Fires once at the very first logical time step.
//===----------------------------------------------------------------------===//

def RFlow_StartupOp : RFlow_Op<"startup", [
    HasParent<"ReactorOp">
]> {
    let summary = "Startup trigger that fires at the first logical time step";

    let description = [{
        Produces an opaque trigger value representing the startup event.
        The result can be passed as a source argument to `rflow.reaction`.

        Syntax:
```mlir
        %startup = rflow.startup : !rflow.trigger
```
    }];

    let results = (outs RFlow_TriggerType:$result);

    let assemblyFormat = [{ attr-dict `:` type($result) }];
}

//===----------------------------------------------------------------------===//
// ShutdownOp
//
// Produces an SSA value of type `!rflow.trigger` representing the shutdown
// trigger. Fires once when the program is about to terminate.
//===----------------------------------------------------------------------===//

def RFlow_ShutdownOp : RFlow_Op<"shutdown", [
    HasParent<"ReactorOp">
]> {
    let summary = "Shutdown trigger that fires when the program terminates";

    let description = [{
        Produces an opaque trigger value representing the shutdown event.
        The result can be passed as a source argument to `rflow.reaction`.

        Syntax:
```mlir
        %shutdown = rflow.shutdown : !rflow.trigger
```
    }];

    let results = (outs RFlow_TriggerType:$result);

    let assemblyFormat = [{ attr-dict `:` type($result) }];
}

//===----------------------------------------------------------------------===//
// TimerOp
//
// Produces an SSA value of type `!rflow.timer` representing a periodic timer.
// The timer fires at the given offset and repeats with the given period.
//===----------------------------------------------------------------------===//

def RFlow_TimerOp : RFlow_Op<"timer", [
    HasParent<"ReactorOp">,
    AttrSizedOperandSegments
]> {
    let summary = "A periodic timer trigger";

    let description = [{
        Declares a timer with an offset and a period. Both values are normalized
        to nanoseconds before entering the IR. Each value may be either a static
        integer or a dynamic i64 SSA value, such as a reactor parameter.
        Produces an SSA value of type `!rflow.timer` that can be passed as a
        source argument to `rflow.reaction`.

        Syntax:
```mlir
        %t = rflow.timer (0, 1000000000) : !rflow.timer loc("t")
        %u = rflow.timer (0, %period) : !rflow.timer loc("u")
```
    }];

    let arguments = (ins
        SymbolNameAttr:$sym_name,
        OptionalAttr<I64Attr>:$static_offset,
        OptionalAttr<I64Attr>:$static_period,
        Optional<I64>:$dynamic_offset,
        Optional<I64>:$dynamic_period
    );

    let results = (outs RFlow_TimerType:$result);

    let hasCustomAssemblyFormat = 1;
    let hasVerifier = 1;
}

//===----------------------------------------------------------------------===//
// ReactionOp
//
// Defines a named reaction inside a reactor. A reaction has sources that
// activate it, observers it may read without being activated by them, and
// effects that it produces.
//
// The reaction body is a region that may capture block arguments of the
// enclosing reactor (input/output ports, etc.). Results of the ReactionOp
// are SSA values that can be used at reactor scope (e.g., to feed OutputOp).
//===----------------------------------------------------------------------===//

def RFlow_ReactionOp : RFlow_Op<"reaction", [
    //Symbol,
    HasParent<"ReactorOp">,
    AttrSizedOperandSegments
    //NoTerminator
]> {
    let summary = "A reaction within a reactor";

    let description = [{
        Defines a reaction with explicit source, observer, and effect name
        lists. Sources activate the reaction. Observers can be read by the
        reaction without activating it. Effects are values produced by the
        reaction for code generation.

        Syntax:
```mlir
        "rflow.reaction"() ({
        ^bb0(%tick: !rflow.timer, %out: !rflow.output<i32>):
            %c = arith.constant 42 : i32
        }) {
            function_type = (!rflow.timer) -> (!rflow.output<i32>),
            sources = ["tick"],
            observers = [],
            effects = ["out"],
            sym_name = "send"
        } : () -> ()
```
    }];

    let arguments = (ins
        OptionalAttr<SymbolNameAttr>:$sym_name,
        Variadic<AnyType>:$sourcetypes,
        Variadic<AnyType>:$observertypes,
        Variadic<AnyType>:$effecttypes,
        ArrayAttr:$sources,
        ArrayAttr:$observers,
        ArrayAttr:$effects,
        ElementsAttr:$sourceblock
    );

    //let regions = (region AnyRegion:$body);
    let assemblyFormat = "($sym_name^)? (`sources` `(`$sourcetypes^ `:` type($sourcetypes) `)`)? (`observers` `(`$observertypes^ `:` type($observertypes) `)`)? (`effects` `(`$effecttypes^ `:` type($effecttypes) `)`)?  attr-dict";

    //let hasCustomAssemblyFormat = 1;
    //let hasVerifier = 1;
}

//===----------------------------------------------------------------------===//
// StateOp
//
// Declares a named persistent state variable inside a reactor.
// State persists across reaction firings and can be read with `rflow.load`
// and written with `rflow.store`. An optional initial value can be provided.
//===----------------------------------------------------------------------===//

def RFlow_StateOp : RFlow_Op<"state", [
    HasParent<"ReactorOp">,
    AllTypesMatch<["initValue", "result"]>,
]> {
    let summary = "A state variable within a reactor";

    let description = [{
        Declares a typed state variable that persists across reactions.
        Produces an SSA value used with `rflow.load` and `rflow.store`.
        An optional initial value is specified after `=`.

        Syntax:
```mlir
        %arg3 = rflow.state 0 : i32 loc("counter")
        %arg1 = rflow.state %arg0 : i32 loc("data")
```
    }];

    let arguments = (ins AnyType:$initValue);
    let results = (outs AnyType:$result);

    let assemblyFormat = [{
      $initValue attr-dict `:` type($result)
    }];
    let hasCanonicalizer = 1;
}

//===----------------------------------------------------------------------===//
// ActionOp
//
// Produces an SSA value of type `!rflow.action`. The kind keyword selects
// logical or physical. Startup and shutdown are handled by StartupOp and
// ShutdownOp respectively.
//===----------------------------------------------------------------------===//

def RFlow_ActionOp : RFlow_Op<"action", [
    HasParent<"ReactorOp">
]> {
    let summary = "An action that can be scheduled";

    let description = [{
        Declares a logical or physical action. Produces an SSA value of type
        `!rflow.action` that can be passed to `rflow.schedule` or used as a
        reaction source. An optional payload type and minimum delay can be
        specified.

        Syntax:
```mlir
        %a = rflow.action logical : !rflow.action
        %b = rflow.action physical : !rflow.action
        %c = rflow.action logical min_delay = 1000000000 : !rflow.action
```
    }];

    let arguments = (ins
        UnitAttr:$is_logical,
        OptionalAttr<I64Attr>:$min_delay,
        OptionalAttr<I64Attr>:$min_spacing,
        OptionalAttr<I64Attr>:$max_pending_events,
        OptionalAttr<TypeAttr>:$payload_type
    );

    let results = (outs RFlow_ActionType:$result);

    let assemblyFormat = [{
      (`logical` $is_logical^):(`physical`)? (`min_delay` `=` $min_delay^)? attr-dict `:` type($result)
    }];
    //let hasCustomAssemblyFormat = 1;
    //let hasVerifier = 1;
    let hasCanonicalizer = 1;
}

//===----------------------------------------------------------------------===//
// LoadOp
//
// Reads the current value of a state variable passed as an SSA value.
//===----------------------------------------------------------------------===//

def RFlow_LoadOp : RFlow_Op<"load", []> {
    let summary = "Load the value of a state variable";

    let description = [{
        Reads the current value from a state variable SSA handle.

        Example:
```mlir
        %val = rflow.load %state : i32 -> i32
```
    }];

    let arguments = (ins AnyType:$state);
    let results = (outs AnyType:$result);

    let assemblyFormat = [{
        $state `:` type($state) `->` type($result) attr-dict
    }];

    let hasVerifier = 1;
}

//===----------------------------------------------------------------------===//
// StoreOp
//
// Writes a value to a state variable passed as an SSA value.
//===----------------------------------------------------------------------===//

def RFlow_StoreOp : RFlow_Op<"store", []> {
    let summary = "Store a value to a state variable or output port";
    let description = [{
        Writes an SSA value to a target, which can be either a state
        variable handle or an output port. The target comes first,
        followed by the value.
        Example:
```mlir
        rflow.store %state, %new : index, index
        rflow.store %out, %val : !rflow.output<i32>, i32
```
    }];
    let arguments = (ins AnyType:$target, AnyType:$value);
    let assemblyFormat = [{
        $target `,` $value `:` type($target) `,` type($value) attr-dict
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

def RFlow_ScheduleOp : RFlow_Op<"schedule", []> {
    let summary = "Schedule an action for a future logical time";

    let description = [{
        Schedules an action SSA value, optionally with a payload value and/or
        a delay in nanoseconds relative to the current logical time.

        Syntax:
```mlir
        rflow.schedule %a
        rflow.schedule %a(%val : i32)
        rflow.schedule %a(%val : i32) delay = 1000000000
```
    }];

    let arguments = (ins
        RFlow_ActionType:$action,
        Optional<AnyType>:$value,
        OptionalAttr<I64Attr>:$delay
    );

    let assemblyFormat = [{
        $action (`(` $value^ `:` type($value) `)`)? (`delay` `=` $delay^)? attr-dict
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

def RFlow_ParameterOp : RFlow_Op<"parameter", [ ]> {
    let summary = "Declare a reactor parameter";

    let description = [{
        Declares a typed parameter for the enclosing reactor. Parameters are
        visible as symbols within the reactor body. Concrete values are
        supplied when the reactor is instantiated.
        Syntax:
```mlir
        %limit = rflow.parameter : i32 loc("limit")
```
    }];

    let arguments = (ins
        OptionalAttr<AnyAttr>:$init
    );

    let results = (outs AnyType:$result);

    let hasCustomAssemblyFormat = 1;
    let hasVerifier = 1;
}

//===----------------------------------------------------------------------===//
// TimeOp
//
// Unified time query operation. Replaces the former GetTimeOp, ElapsedOp,
// and TagOp with a single op whose behaviour is selected by a keyword.
//===----------------------------------------------------------------------===//

def RFlow_TimeOp : RFlow_Op<"time", []> {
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

#endif// RFLOW_OPS
 
