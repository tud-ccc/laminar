//===- Types.td - rflow dialect type definitions ------------------*- tablegen -*-===//
//
// This is the definitions file for the rflow dialect types.
//
//===----------------------------------------------------------------------===//

#ifndef RFLOW_TYPES
#define RFLOW_TYPES

include "rflow-mlir/Dialect/RFlow/IR/RFlowAttributes.td"

include "mlir/IR/BuiltinTypes.td"
include "mlir/IR/BuiltinTypeInterfaces.td"
include "mlir/IR/BuiltinAttributes.td"
include "mlir/IR/BuiltinAttributeInterfaces.td"
include "mlir/IR/AttrTypeBase.td"

//===----------------------------------------------------------------------===//
// InputType
//
// Wraps an element type T to mark a reactor block argument as an input port.
// Block arguments of type `!rflow.input<T>` are produced by the ReactorOp
// parser for each declared input port and passed to reactions as a source or
// observer.
//===----------------------------------------------------------------------===//

def RFlow_InputType : RFlow_Type<"Input", []> {
    let mnemonic = "input";
    let summary = "Input port type wrapping element type T";

    let parameters = (ins "mlir::Type":$elementType, DefaultValuedParameter<"std::optional<int>","1">:$width);
    let assemblyFormat = "`<` $elementType ( `[` $width^ `]` )? `>`";

    let description = [{
        Marks a reactor block argument as a typed input port. The element
        type T is the type of the value carried by the port. Reactions receive
        the port as a source or observer operand.

        Example:
```mlir
        %in: !rflow.input<i32>
```
    }];
}

//===----------------------------------------------------------------------===//
// OutputType
//
// Wraps an element type T to mark a reactor block argument as an output port.
// Block arguments of type `!rflow.output<T>` are produced by the ReactorOp
// parser for each declared output port and passed to reactions as an effect.
//===----------------------------------------------------------------------===//

def RFlow_OutputType : RFlow_Type<"Output", []> {
    let mnemonic = "output";
    let summary = "Output port type wrapping element type T";

    let parameters = (ins "mlir::Type":$elementType, DefaultValuedParameter<"std::optional<int>","1">:$width);
    let assemblyFormat = "`<` $elementType ( `[` $width^ `]` )? `>`";

    let description = [{
        Marks a reactor block argument as a typed output port. The element
        type T is the type of the value emitted on the port. Reactions receive
        output ports as effect operands.

        Example:
```mlir
        %out: !rflow.output<i32>
```
    }];
}

//===----------------------------------------------------------------------===//
// TimerType
//
// Represents a timer SSA value inside a reactor body. Produced by
// `rflow.timer` and passed as a source argument to reactions.
//===----------------------------------------------------------------------===//

def RFlow_TimerType : RFlow_Type<"Timer", []> {
    let mnemonic = "timer";
    let summary = "Timer trigger value type";

    let description = [{
        An opaque handle to a timer declared inside a reactor. Produced by
        `rflow.timer` and used as a source argument in `rflow.reaction`.

        Example:
```mlir
        %t = rflow.timer @t (0, 1000000000) : !rflow.timer
```
    }];
}

//===----------------------------------------------------------------------===//
// ActionType
//
// Represents an action SSA value inside a reactor body. Produced by
// `rflow.action` and passed to reactions as a source or effect.
//===----------------------------------------------------------------------===//

def RFlow_ActionType : RFlow_Type<"Action", []> {
    let mnemonic = "action";
    let summary = "Action value type";

    let description = [{
        An opaque handle to a logical or physical action declared inside
        a reactor. Produced by `rflow.action` and used as a reaction source or
        effect.

        Example:
```mlir
        %a = rflow.action logical : !rflow.action
```
    }];
}

//===----------------------------------------------------------------------===//
// StartupType
//
// Represents a startup event SSA value inside a reactor body. Produced by
// `rflow.startup` and passed as a source argument to reactions.
//===----------------------------------------------------------------------===//

def RFlow_StartupType : RFlow_Type<"Startup", []> {
    let mnemonic = "startup";
    let summary = "Startup event value type";

    let description = [{
        An opaque handle to a startup event. Produced by `rflow.startup` and
        used as a source argument in `rflow.reaction`.

        Example:
```mlir
        %startup = rflow.startup : !rflow.startup
```
    }];
}

//===----------------------------------------------------------------------===//
// ShutdownType
//
// Represents a shutdown event SSA value inside a reactor body. Produced by
// `rflow.shutdown` and passed as a source argument to reactions.
//===----------------------------------------------------------------------===//

def RFlow_ShutdownType : RFlow_Type<"Shutdown", []> {
    let mnemonic = "shutdown";
    let summary = "Shutdown event value type";

    let description = [{
        An opaque handle to a shutdown event. Produced by `rflow.shutdown` and
        used as a source argument in `rflow.reaction`.

        Example:
```mlir
        %shutdown = rflow.shutdown : !rflow.shutdown
```
    }];
}

//===----------------------------------------------------------------------===//
// InstanceType
//
// Represents an instantiated reactor handle inside a reactor or deployment
// body. Produced by `rflow.instance` and consumed by `rflow.connect`.
//===----------------------------------------------------------------------===//

def RFlow_InstanceType : RFlow_Type<"Instance", []> {
    let mnemonic = "instance";
    let summary = "Reactor instance handle type";

    let description = [{
        An opaque handle to an instantiated reactor. The handle is named by
        the instance operation location and can be used by connection
        operations to refer to instance ports.

        Example:
```mlir
        %ping = rflow.instance @Ping (%count : index) loc("ping")
```
    }];
}

#endif // RFLOW_TYPES
