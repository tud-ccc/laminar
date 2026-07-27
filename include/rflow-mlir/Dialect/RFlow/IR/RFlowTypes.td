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

    let parameters = (ins "mlir::Type":$elementType);
    let assemblyFormat = "`<` $elementType `>`";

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

    let parameters = (ins "mlir::Type":$elementType);
    let assemblyFormat = "`<` $elementType `>`";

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
// TriggerType
//
// Represents a startup or shutdown trigger SSA value inside a reactor body.
// Produced by `rflow.startup` or `rflow.shutdown` and passed as a source
// argument to reactions.
//===----------------------------------------------------------------------===//

def RFlow_TriggerType : RFlow_Type<"Trigger", []> {
    let mnemonic = "trigger";
    let summary = "Startup or shutdown trigger value type";

    let description = [{
        An opaque handle to a startup or shutdown trigger. Produced by
        `rflow.startup` or `rflow.shutdown` and used as a source argument
        in `rflow.reaction`.

        Example:
```mlir
        %startup  = rflow.startup  : !rflow.trigger
        %shutdown = rflow.shutdown : !rflow.trigger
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
