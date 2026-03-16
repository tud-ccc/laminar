#ifndef RFLOW_TYPES
#define RFLOW_TYPES


include "reactorflow-mlir/Dialect/rflow/IR/Dialect.td"

include "mlir/IR/AttrTypeBase.td"

//===----------------------------------------------------------------------===//
// TimeType
//===----------------------------------------------------------------------===//

def Rflow_TimeType : Rflow_Type<"Time", []> {
    let mnemonic = "time";
    let summary = "Lingua Franca time type";
    
    let description = [{
        Represents a time value in Lingua Franca.
        
        Example:
```mlir
        %t = ... : !rflow.time
```
    }];
}

//===----------------------------------------------------------------------===//
// InputType
//===----------------------------------------------------------------------===//

def Rflow_InputType : Rflow_Type<"Input", []> {
    let mnemonic = "input";
    let summary = "An input port type carrying a value of type T";

    let parameters = (ins "mlir::Type":$elementType);

    let assemblyFormat = "`<` $elementType `>`";

    let description = [{
        Represents an input port in a reactor.

        Example:
```mlir
        rflow.reactor @Receiver(%in: !rflow.input<i32>)
```
    }];
}

//===----------------------------------------------------------------------===//
// OutputType
//===----------------------------------------------------------------------===//

def Rflow_OutputType : Rflow_Type<"Output", []> {
    let mnemonic = "output";
    let summary = "An output port type carrying a value of type T";

    let parameters = (ins "mlir::Type":$elementType);

    let assemblyFormat = "`<` $elementType `>`";

    let description = [{
        Represents an output port in a reactor.

        Example:
```mlir
        rflow.reactor @Sender() -> (%out: !rflow.output<i32>)
```
    }];
}

#endif // RFLOW_TYPES