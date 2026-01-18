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
    SymbolTable,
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

    let hasVerifier = 1;
}

//===----------------------------------------------------------------------===//
// InputOp
//===----------------------------------------------------------------------===//

def LF_InputOp : LF_Op<"input", [Symbol]> {
    let summary = "Declare an input port";
    
    let description = [{
        Declares an input port for a reactor. Input ports receive data
        from connections.
        
        Example:
```mlir
        lf.reactor @Receiver {
            lf.input @in : i32
        }
```
    }];

    let arguments = (ins 
        SymbolNameAttr:$sym_name,
        TypeAttr:$type
    );

    let assemblyFormat = [{
        $sym_name `:` $type attr-dict
    }];
}

//===----------------------------------------------------------------------===//
// OutputOp
//===----------------------------------------------------------------------===//

def LF_OutputOp : LF_Op<"output", [Symbol]> {
    let summary = "Declare an output port";
    
    let description = [{
        Declares an output port for a reactor. Output ports send data
        through connections.
        
        Example:
```mlir
        lf.reactor @Sender {
            lf.output @out : i32
        }
```
    }];

    let arguments = (ins 
        SymbolNameAttr:$sym_name,
        TypeAttr:$type
    );

    let assemblyFormat = [{
        $sym_name `:` $type attr-dict
    }];
}

//===----------------------------------------------------------------------===//
// ConnectionOp
//===----------------------------------------------------------------------===//

def LF_ConnectionOp : LF_Op<"connection", []> {
    let summary = "Connect an output port to an input port";
    
    let description = [{
        Creates a connection from an output port to an input port.
        Uses nested symbol references to identify ports.
        
        Example:
```mlir
        lf.reactor @Main {
            lf.instance @s of @Sender
            lf.instance @r of @Receiver
            lf.connection @s::@out -> @r::@in
        }
```
    }];

    let arguments = (ins 
        SymbolRefAttr:$source,
        SymbolRefAttr:$destination
    );

    let assemblyFormat = [{
        $source `->` $destination attr-dict
    }];

    let hasVerifier = 1;
}

//===----------------------------------------------------------------------===//
// TimerOp
//===----------------------------------------------------------------------===//

def LF_TimerOp : LF_Op<"timer", [Symbol]> {
    let summary = "Declare a timer";
    
    let description = [{
        Declares a timer that can trigger reactions periodically.
        Time values are in nanoseconds.
        
        Example:
```mlir
        lf.reactor @Sender {
            lf.timer @t offset = 0 period = 1000000000
        }
```
    }];

    let arguments = (ins 
        SymbolNameAttr:$sym_name,
        OptionalAttr<I64Attr>:$offset,
        OptionalAttr<I64Attr>:$period
    );

    let assemblyFormat = [{
        $sym_name (`offset` `=` $offset^)? (`period` `=` $period^)? attr-dict
    }];
}

//===----------------------------------------------------------------------===//
// ReactionOp
//===----------------------------------------------------------------------===//

def LF_ReactionOp : LF_Op<"reaction", [IsolatedFromAbove]> {
    let summary = "Define a reaction";
    
    let description = [{
        Defines a reaction that executes when triggered. Triggers can be
        timers, input ports, or actions. Effects are output ports that
        the reaction may write to.
        
        Example:
```mlir
        lf.reactor @Sender {
            lf.output @out : i32
            lf.timer @t
            lf.reaction triggers = [@t] effects = [@out] {
                // reaction body
            }
        }
```
    }];

    let arguments = (ins
        SymbolRefArrayAttr:$triggers,
        OptionalAttr<SymbolRefArrayAttr>:$effects
    );

    let regions = (region AnyRegion:$body);

    let assemblyFormat = [{
        `triggers` `=` $triggers (`effects` `=` $effects^)? attr-dict-with-keyword $body
    }];

    let hasVerifier = 1;
}

//===----------------------------------------------------------------------===//
// StateOp
//===----------------------------------------------------------------------===//

def LF_StateOp : LF_Op<"state", [Symbol]> {
    let summary = "Declare a state variable";
    
    let description = [{
        Declares a state variable within a reactor. State variables
        persist across reactions and can be read/written by reactions.
        
        Example:
```mlir
        lf.reactor @Counter {
            lf.state @count : i32 = 0
        }
```
    }];

    let arguments = (ins 
        SymbolNameAttr:$sym_name,
        TypeAttr:$type,
        OptionalAttr<AnyAttr>:$init
    );

    let assemblyFormat = [{
        $sym_name `:` $type (`=` $init^)? attr-dict
    }];
}

#endif 
