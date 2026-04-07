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
        receive the port as a block argument and unwrap it with `rflow.input`.

        Example:
```mlir
        rflow.reactor @Receiver(%in: !rflow.input<i32>) {
            rflow.reaction @handle(%port: !rflow.input<i32>) {
                %v = rflow.input %port : !rflow.input<i32> -> i32
                rflow.yield
            } {triggers = [@in]}
        }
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
        type T is the type of the value emitted on the port. After a reaction
        produces a result, it is routed to the port with `rflow.output`.

        Example:
```mlir
        rflow.reactor @Sender() -> (%out: !rflow.output<i32>) {
            %val = rflow.reaction @send() -> i32 {
                %c = arith.constant 42 : i32
                rflow.yield %c : i32
            } {triggers = [@t]}
            rflow.output %val to %out : i32 -> !rflow.output<i32>
        }
```
    }];
}

#endif // RFLOW_TYPES