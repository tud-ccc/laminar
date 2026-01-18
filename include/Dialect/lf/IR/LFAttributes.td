#ifndef LF_ATTRIBUTES_TD
#define LF_ATTRIBUTES_TD

include "mlir/IR/AttrTypeBase.td"
include "mlir/IR/EnumAttr.td"
include "LFDialect.td"

//===----------------------------------------------------------------------===//
// LF Attributes base class
//===----------------------------------------------------------------------===//

class LF_Attr<string name, string attrMnemonic, list<Trait> traits = []>
    : AttrDef<LF_Dialect, name, traits> {
    let mnemonic = attrMnemonic;
}

//===----------------------------------------------------------------------===//
// TimeAttr
//===----------------------------------------------------------------------===//

def LF_TimeAttr : LF_Attr<"Time", "time"> {
    let summary = "A time value with unit";
    
    let description = [{
        Represents a time value with a unit in Lingua Franca.
        
        Example:
```mlir
        #lf.time<1, "sec">   // 1 second
        #lf.time<100, "msec"> // 100 milliseconds
```
    }];

    let parameters = (ins
        "int64_t":$value,
        "TimeUnit":$unit
    );

    let assemblyFormat = "`<` $value `,` $unit `>`";
}

#endif // LF_ATTRIBUTES_TD