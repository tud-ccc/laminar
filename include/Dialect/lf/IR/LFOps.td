#ifndef LF_OPS_TD
#define LF_OPS_TD

include "mlir/IR/OpBase.td"
include "mlir/IR/SymbolInterfaces.td"
include "LFDialect.td"

//===----------------------------------------------------------------------===//
// Base class for all LF operations
//===----------------------------------------------------------------------===//

class LF_Op<string mnemonic, list<Trait> traits = []> :
    Op<LF_Dialect, mnemonic, traits>;



//===----------------------------------------------------------------------===//
// ReactorOp
//===----------------------------------------------------------------------===//

def LF_ReactorOp : LF_Op<"reactor", [
    IsolatedFromAbove,
    Symbol,
    SingleBlock,
    NoTerminator
]> {
    let summary = "Define a Lingua Franca reactor";
    
    let description = [{
        Defines a reactor which is the basic unit of computation in Lingua Franca.
        
        Example:
```mlir
        lf.reactor @MyReactor {
        }
```
    }];

    let arguments = (ins SymbolNameAttr:$sym_name);
    let regions = (region SizedRegion<1>:$body);

    let assemblyFormat = [{
        $sym_name attr-dict-with-keyword $body
    }];
}

//===----------------------------------------------------------------------===//
// InstanceOp
//===----------------------------------------------------------------------===//

def LF_InstanceOp : LF_Op<"instance", [Symbol]> {
    let summary = "Instantiate a reactor";
    
    let description = [{
        Creates an instance of a reactor within another reactor.
        
        Example:
```mlir
        lf.reactor @Main {
            lf.instance @s of @Sender
        }
```
    }];

    let arguments = (ins 
        SymbolNameAttr:$sym_name,
        FlatSymbolRefAttr:$reactor_type
    );

    let assemblyFormat = [{
        $sym_name `of` $reactor_type attr-dict
    }];
}



#endif 
