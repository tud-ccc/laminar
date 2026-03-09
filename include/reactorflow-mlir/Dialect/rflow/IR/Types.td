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

#endif // RFLOW_TYPES