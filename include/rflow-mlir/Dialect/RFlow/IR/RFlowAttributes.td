//===- Attributes.td - rflow dialect attribute definitions -*-tablegen -*-===//
//
// This is the definitions file for the rflow dialect attributes.
//
//===----------------------------------------------------------------------===//

#ifndef RFLOW_ATTRIBUTES
#define RFLOW_ATTRIBUTES

include "rflow-mlir/Dialect/RFlow/IR/RFlowBase.td"
include "rflow-mlir/Dialect/RFlow/RFlowEnums.td"

include "mlir/IR/AttrTypeBase.td"
include "mlir/IR/EnumAttr.td"

//===----------------------------------------------------------------------===//
// TimeAttr
//===----------------------------------------------------------------------===//

def RFlow_TimeAttr : RFlow_Attr<"Time", []> {
    let mnemonic = "time";
    let summary = "A time value with unit";
    
    let description = [{
        Represents a time value with a unit in Lingua Franca.
        
        Example:
```mlir
        #rflow.time<1, "sec">   // 1 second
        #rflow.time<100, "msec"> // 100 milliseconds
```
    }];

    let parameters = (ins
        "int64_t":$value,
        "TimeUnit":$unit
    );

    let assemblyFormat = "`<` $value `,` $unit `>`";
}

#endif // RFLOW_ATTRIBUTES
