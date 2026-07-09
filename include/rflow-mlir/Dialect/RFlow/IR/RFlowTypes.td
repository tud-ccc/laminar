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
// TimeType
//
// Represents an opaque Lingua Franca time value (nanoseconds since epoch).
// Used as a typed container wherever a time point needs to be passed as
// an SSA value without further arithmetic at the dialect level.
//===----------------------------------------------------------------------===//

def RFlow_TimeType : RFlow_Type<"Time", []> {
    let mnemonic = "time";
    let summary = "Lingua Franca time value type";

    let description = [{
        An opaque time value expressed in nanoseconds. Produced by time-query
        operations such as `rflow.time logical` and consumed by downstream
        logic or lowering passes.

        Example:
```mlir
        %t = rflow.time logical : i64
```
    }];
}

//===----------------------------------------------------------------------===//
// InputType
//
// Wraps an element type T to mark a reactor block argument as an input port.
// Block arguments of type `!rflow.input<T>` are produced by the ReactorOp
// parser for each declared input port and passed into the reaction body.
// Use `rflow.input` to unwrap the value inside a reaction.
//===----------------------------------------------------------------------===//

def RFlow_InputType : RFlow_Type<"Input", []> {
    let mnemonic = "input";
    let summary = "Input port type wrapping element type T";

    let parameters = (ins "mlir::Type":$elementType);
    let assemblyFormat = "`<` $elementType `>`";

    let description = [{
        Marks a reactor block argument as a typed input port. The element
        type T is the type of the value carried by the port. Reactions
        receive the port as a block argument and read it with `rflow.load`.

        Example:
```mlir
        "rflow.reactor"() ({
          ^bb0(%in: !rflow.input<i32> loc("in")):
            "rflow.reaction"() ({
              ^bb0(%in_arg: !rflow.input<i32>):
                %v = rflow.load %in_arg : !rflow.input<i32> -> i32
            }) {function_type = (!rflow.input<i32>) -> (),
                triggers = ["in"], observes = [], sources = [],
                sym_name = "handle"} : () -> ()
        }) {function_type = (!rflow.input<i32>) -> (),
            input_names = ["in"], output_names = [], sym_name = "Receiver"} : () -> ()
```
    }];
}

//===----------------------------------------------------------------------===//
// OutputType
//
// Wraps an element type T to mark a reactor block argument as an output port.
// Block arguments of type `!rflow.output<T>` are produced by the ReactorOp
// parser for each declared output port. Use `rflow.output` at reactor scope
// to route a reaction result to the port.
//===----------------------------------------------------------------------===//

def RFlow_OutputType : RFlow_Type<"Output", []> {
    let mnemonic = "output";
    let summary = "Output port type wrapping element type T";

    let parameters = (ins "mlir::Type":$elementType);
    let assemblyFormat = "`<` $elementType `>`";

    let description = [{
        Marks a reactor block argument as a typed output port. The element
        type T is the type of the value emitted on the port. Reactions write
        output ports with `rflow.store`.

        Example:
```mlir
        "rflow.reactor"() ({
          ^bb0(%out: !rflow.output<i32> loc("out")):
            "rflow.reaction"() ({
              ^bb0(%out_arg: !rflow.output<i32>):
                %c = arith.constant 42 : i32
                rflow.store %out_arg, %c : !rflow.output<i32>, i32
            }) {function_type = () -> (!rflow.output<i32>),
                triggers = [], observes = [], sources = ["out"],
                sym_name = "send"} : () -> ()
        }) {function_type = () -> (!rflow.output<i32>),
            input_names = [], output_names = ["out"], sym_name = "Sender"} : () -> ()
```
    }];
}

//===----------------------------------------------------------------------===//
// TimerType
//
// Represents a timer SSA value inside a reactor body. Produced by
// `rflow.timer` and passed as a trigger argument to reactions.
//===----------------------------------------------------------------------===//

def RFlow_TimerType : RFlow_Type<"Timer", []> {
    let mnemonic = "timer";
    let summary = "Timer trigger value type";

    let description = [{
        An opaque handle to a timer declared inside a reactor. Produced by
        `rflow.timer` and used as a trigger argument in `rflow.reaction`.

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
// `rflow.action.logical` or `rflow.action.physical` and can be passed
// to `rflow.schedule` or used as a reaction trigger.
//===----------------------------------------------------------------------===//

def RFlow_ActionType : RFlow_Type<"Action", []> {
    let mnemonic = "action";
    let summary = "Action value type";

    let description = [{
        An opaque handle to a logical or physical action declared inside
        a reactor. Produced by `rflow.action.logical` / `rflow.action.physical`
        and consumed by `rflow.schedule` or used as a reaction trigger.

        Example:
```mlir
        %a = rflow.action.logical : !rflow.action
```
    }];
}

//===----------------------------------------------------------------------===//
// TriggerType
//
// Represents a startup or shutdown trigger SSA value inside a reactor body.
// Produced by `rflow.startup` or `rflow.shutdown` and passed as a trigger
// argument to reactions.
//===----------------------------------------------------------------------===//

def RFlow_TriggerType : RFlow_Type<"Trigger", []> {
    let mnemonic = "trigger";
    let summary = "Startup or shutdown trigger value type";

    let description = [{
        An opaque handle to a startup or shutdown trigger. Produced by
        `rflow.startup` or `rflow.shutdown` and used as a trigger argument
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
