#ifndef LF_TYPES_TD
#define LF_TYPES_TD

include "mlir/IR/AttrTypeBase.td"
include "LFDialect.td"

//===----------------------------------------------------------------------===//
// LF Types base class
//===----------------------------------------------------------------------===//

class LF_Type<string name, string typeMnemonic, list<Trait> traits = []>
    : TypeDef<LF_Dialect, name, traits> {
    let mnemonic = typeMnemonic;
}

//===----------------------------------------------------------------------===//
// TimeType
//===----------------------------------------------------------------------===//

def LF_TimeType : LF_Type<"Time", "time"> {
    let summary = "Lingua Franca time type";
    
    let description = [{
        Represents a time value in Lingua Franca.
        
        Example:
```mlir
        %t = ... : !lf.time
```
    }];
}

#endif // LF_TYPES_TD