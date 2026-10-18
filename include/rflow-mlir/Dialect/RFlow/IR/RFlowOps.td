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
            "rflow.reaction"(%t, %out) {
                effects = ["out"], observers = [],
                operand_segment_sizes = array<i32: 1, 0, 1>,
                sourceblock = dense<0> : tensor<1xui8>,
                sources = ["t"], sym_name = "send"
            } : (!rflow.timer, !rflow.output<i32>) -> ()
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
        OptionalAttr<SymbolNameAttr>:$sym_name,
        ElementsAttr:$sourceblock
    );

    let assemblyFormat = "($sym_name^)? attr-dict";
    //let hasCustomAssemblyFormat = 1;

    //let hasVerifier = 1;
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
        OptionalAttr<I64Attr>:$width,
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
    let hasCustomAssemblyFormat = 1;
    let hasVerifier = 1;
}

//===----------------------------------------------------------------------===//
// GetPortOp
//
// Brings a port of a nested reactor instance into the enclosing reactor's SSA
// scope. The port index is canonical; port_name and the NameLoc preserve the
// source-level name and are checked by the verifier.
//===----------------------------------------------------------------------===//

def RFlow_GetPortOp : RFlow_Op<"get_port", [
    HasParent<"ReactorOp">
]> {
    let summary = "Get a port from a nested reactor instance";

    let description = [{
        Resolves an input or output port of a nested reactor instance and
        exposes it as an SSA value in the enclosing reactor. A present
        `isoutput` attribute selects an output port; its absence selects an
        input port.

        Syntax:
```mlir
        %nested_out = rflow.get_port %nested:output(0) {
          isoutput, port_name = "out"
        } : (!rflow.instance) -> (!rflow.output<i32>) loc("nested.out")

        %nested_in = rflow.get_port %nested:input(0) {
          port_name = "in"
        } : (!rflow.instance) -> (!rflow.input<i32>) loc("nested.in")
```
    }];

    let arguments = (ins
        RFlow_InstanceType:$instance,
        I64Attr:$port,
        UnitAttr:$isoutput,
        StrAttr:$port_name
    );

    let results = (outs AnyType:$result);

    let hasCustomAssemblyFormat = 1;
    let hasVerifier = 1;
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
        rflow.connect(%sender[0]:output(0)[0], %receiver[0]:input(0)[0])
```
    }];

    let arguments = (ins
        RFlow_InstanceType:$source,
        RFlow_InstanceType:$dest,
        I64Attr:$source_port,
        I64Attr:$dest_port,
        UnitAttr:$is_physical_port,
        OptionalAttr<I64Attr>:$source_bank_index,
        OptionalAttr<I64Attr>:$dest_bank_index,
        OptionalAttr<I64Attr>:$source_port_index,
        OptionalAttr<I64Attr>:$dest_port_index,
        OptionalAttr<I64Attr>:$after,
        OptionalAttr<I64Attr>:$buffer,
        OptionalAttr<I64Attr>:$maxwait,
        OptionalAttr<StrAttr>:$link_left,
        OptionalAttr<StrAttr>:$link_right,
        OptionalAttr<DictionaryAttr>:$mapportname,
        OptionalAttr<I64Attr>:$unique_id
    );
    let assemblyFormat = "`(` $source ( `[` $source_bank_index^ `]` )? `:` `output` `(` $source_port `)` ( `[` $source_port_index^ `]` )? `,`  $dest ( `[` $dest_bank_index^ `]` )? `:` `input` `(` $dest_port `)` ( `[` $dest_port_index^ `]` )? `)` attr-dict";
    //let hasCustomAssemblyFormat = 1;
    let hasVerifier = 1;
}

//===----------------------------------------------------------------------===//
// PortForwardOp
//
// Binds a parent reactor port directly to a child instance port. This is the
// LF port-forwarding pattern (`in -> x.in` or `x.out -> out`), which maps to
// LF_PORT_BIND in reactor-uc rather than a scheduled data copy.
//
// Two valid forms:
//   parent !rflow.input<T>  -> child  !rflow.input<T>   (forward input down)
//   child  !rflow.output<T> -> parent !rflow.output<T>  (forward output up)
//===----------------------------------------------------------------------===//

def RFlow_PortForwardOp : RFlow_Op<"port_forward", [HasParent<"ReactorOp">]> {
    let summary = "Forward a parent port to a child instance port";

    let description = [{
        Binds a parent reactor port directly to a child instance port. The
        element types on both sides must match. Two forms are valid: forwarding
        a parent input down to a child input, or forwarding a child output up
        to the parent output.

        Syntax:
```mlir
        // parent input -> child input  (in -> x.in)
        rflow.port_forward %in -> %x_in : !rflow.input<i32> -> !rflow.input<i32>
        // child output -> parent output  (x.out -> out)
        rflow.port_forward %x_out -> %out : !rflow.output<i32> -> !rflow.output<i32>
```
    }];

    let arguments = (ins
        AnyType:$source,
        AnyType:$dest,
        OptionalAttr<I64Attr>:$unique_id
    );

    let assemblyFormat = "$source `->` $dest `:` type($source) `->` type($dest) attr-dict";
    let hasVerifier = 1;
}

//===----------------------------------------------------------------------===//
// StartupOp
//
// Produces an SSA value of type `!rflow.startup` representing the startup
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
        %startup = rflow.startup : !rflow.startup
```
    }];

    let results = (outs RFlow_StartupType:$result);

    let assemblyFormat = [{ attr-dict `:` type($result) }];
}

//===----------------------------------------------------------------------===//
// ShutdownOp
//
// Produces an SSA value of type `!rflow.shutdown` representing the shutdown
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
        %shutdown = rflow.shutdown : !rflow.shutdown
```
    }];

    let results = (outs RFlow_ShutdownType:$result);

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
]> {
    let summary = "A periodic timer trigger";

    let description = [{
        Declares a timer with an offset and a period. Both values are normalized
        to nanoseconds before entering the IR. Each value is an i64 SSA value,
        such as a constant or reactor parameter.
        Produces an SSA value of type `!rflow.timer` that can be passed as a
        source argument to `rflow.reaction`.
        Syntax:
```mlir
        %u = rflow.timer (%c0, %period) : !rflow.timer loc("u")
```
    }];

    let arguments = (ins
        I64:$offset,
        I64:$period
    );

    let results = (outs RFlow_TimerType:$result);

    let hasCustomAssemblyFormat = 1;
    let hasVerifier = 1;

    let extraClassDeclaration = [{
        // Returns the offset in nanoseconds from the SSA operand.
        // The operand must be a compile-time constant integer.
        int64_t getOffsetNs();
        // Returns the period in nanoseconds from the SSA operand.
        // The operand must be a compile-time constant integer.
        int64_t getPeriodNs();
    }];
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
// State persists across reaction firings and can be referenced by reactions.
// An optional initial value can be provided.
//===----------------------------------------------------------------------===//

def RFlow_StateOp : RFlow_Op<"state", [
    HasParent<"ReactorOp">,
    AllTypesMatch<["initValue", "result"]>,
]> {
    let summary = "A state variable within a reactor";

    let description = [{
        Declares a typed state variable that persists across reactions and
        produces an SSA value that can be passed to them as an observer or
        effect. An initial value is specified as the operation operand.

        Syntax:
```mlir
        %arg3 = rflow.state 0 : i32 loc("counter")
        %arg1 = rflow.state %arg0 : i32 loc("data")
```
    }];

    let arguments = (ins AnyType:$initValue);
    let results = (outs AnyType:$result);

    let hasCustomAssemblyFormat = 1;
    let hasVerifier = 1;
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
        `!rflow.action` that can be used as a reaction source or effect. An
        optional payload type and minimum delay can be specified.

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

    let hasCustomAssemblyFormat = 1;
    let hasVerifier = 1;
    let hasCanonicalizer = 1;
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

#endif// RFLOW_OPS
 
