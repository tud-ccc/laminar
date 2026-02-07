#ifndef LF_OPS_TD
#define LF_OPS_TD

include "mlir/IR/OpBase.td"
include "mlir/IR/SymbolInterfaces.td"
include "mlir/Interfaces/SideEffectInterfaces.td"
include "LFDialect.td"

//===----------------------------------------------------------------------===//
// Base class for all LF operations
//===----------------------------------------------------------------------===//

class LF_Op<string mnemonic, list<Trait> traits = []> :
    Op<LF_Dialect, mnemonic, traits>;

//===----------------------------------------------------------------------===//
// ReactorOp - with input/output as function signature
// NOTE: No IsolatedFromAbove - reactions can capture reactor's block arguments
//===----------------------------------------------------------------------===//

def LF_ReactorOp : LF_Op<"reactor", [
    Symbol,
    SymbolTable,
    SingleBlock,
    NoTerminator
]> {
    let summary = "Define a Lingua Franca reactor";
    
    let description = [{
        Defines a reactor with inputs as arguments and outputs after '->'.
        Input block arguments can be used directly in reactions.
        Output block arguments are written using lf.set.
        
        Example:
```mlir
        lf.reactor @Sender() -> (%out: i32) {
            lf.timer @t offset = 0 period = 1000000000
            lf.reaction triggers = [@t] effects = [@out] {
                %c = arith.constant 42 : i32
                lf.set %out = %c : i32
                lf.return
            }
        }
        
        lf.reactor @Receiver(%in: i32) -> () {
            lf.reaction triggers = [@in] {
                lf.print %in : i32
                lf.return
            }
        }
```
    }];

    let arguments = (ins 
        SymbolNameAttr:$sym_name,
        TypeAttrOf<FunctionType>:$function_type,
        StrArrayAttr:$input_names,
        StrArrayAttr:$output_names
    );
    
    let regions = (region SizedRegion<1>:$body);

    let extraClassDeclaration = [{
        // Get input types (function arguments)
        ArrayRef<Type> getInputTypes() { return getFunctionType().getInputs(); }
        
        // Get output types (function results)
        ArrayRef<Type> getOutputTypes() { return getFunctionType().getResults(); }
        
        // Get the number of inputs
        unsigned getNumInputs() { return getFunctionType().getNumInputs(); }
        
        // Get the number of outputs  
        unsigned getNumOutputs() { return getFunctionType().getNumResults(); }
        
        // Get block arguments (inputs + outputs)
        Block::BlockArgListType getArguments() { return getBody().getArguments(); }
        
        // Get input arguments
        Block::BlockArgListType getInputs() { 
            return getBody().getArguments().take_front(getNumInputs()); 
        }
        
        // Get output arguments
        Block::BlockArgListType getOutputs() { 
            return getBody().getArguments().drop_front(getNumInputs()); 
        }
        
        // Check if a name is an input port, returns index or -1
        int getInputIndex(StringRef name) {
            auto names = getInputNames();
            for (size_t i = 0; i < names.size(); ++i) {
                if (mlir::cast<StringAttr>(names[i]).getValue() == name)
                    return i;
            }
            return -1;
        }
        
        // Check if a name is an output port, returns index or -1
        int getOutputIndex(StringRef name) {
            auto names = getOutputNames();
            for (size_t i = 0; i < names.size(); ++i) {
                if (mlir::cast<StringAttr>(names[i]).getValue() == name)
                    return i;
            }
            return -1;
        }
    }];

    let hasCustomAssemblyFormat = 1;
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
        lf.reactor @Main() -> () {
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
// InputOp (kept for connection verification)
//===----------------------------------------------------------------------===//

def LF_InputOp : LF_Op<"input", [Symbol]> {
    let summary = "Declare an input port (for connection verification)";
    
    let description = [{
        Declares an input port. Used for connection verification.
        The actual input values come from reactor block arguments.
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
// OutputOp (kept for connection verification)
//===----------------------------------------------------------------------===//

def LF_OutputOp : LF_Op<"output", [Symbol]> {
    let summary = "Declare an output port (for connection verification)";
    
    let description = [{
        Declares an output port. Used for connection verification.
        The actual output values are set via reactor block arguments.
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
        
        Example:
```mlir
        lf.reactor @Main() -> () {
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

def LF_TimerOp : LF_Op<"timer", [
    Symbol,
    HasParent<"ReactorOp">
]> {
    let summary = "A timer that triggers reactions periodically";
    
    let description = [{
        Defines a timer within a reactor. A timer has an offset (initial delay)
        and a period (interval between firings). Both are specified with time
        units.
        
        Syntax:
```mlir
        // Timer with offset and period
        lf.timer @t(0, 1 sec)
        
        // Timer with milliseconds
        lf.timer @heartbeat(0, 100 msec)
        
        // One-shot timer (no period)
        lf.timer @init(100 msec, 0)
```
        
        Supported time units: nsec, usec, msec, sec, min, hour, day, week
    }];

    let arguments = (ins 
        SymbolNameAttr:$sym_name,
        I64Attr:$offset,
        I64Attr:$period,
        StrAttr:$offset_unit,
        StrAttr:$period_unit
    );

    let hasCustomAssemblyFormat = 1;
}

//===----------------------------------------------------------------------===//
// ReactionOp
//===----------------------------------------------------------------------===//
def LF_ReactionOp : LF_Op<"reaction", [
    HasParent<"ReactorOp">,
    SingleBlock,
    NoTerminator
]> {
    let summary = "A reaction that executes when triggers fire";
    
    let description = [{
        Defines a reaction within a reactor. A reaction has triggers that
        cause it to execute, optional sources it can read, and optional
        effects (outputs/actions) it can write.
        
        Syntax:
```mlir
        // Simple: one trigger
        lf.reaction(@timer) {
            lf.return
        }
        
        // With effects
        lf.reaction(@timer) -> (@out) {
            lf.set %out, %value : i32
            lf.return
        }
        
        // Multiple triggers and effects
        lf.reaction(@t, @in) -> (@out1, @out2) {
            ...
        }
```
    }];

    let arguments = (ins 
        SymbolRefArrayAttr:$triggers,
        OptionalAttr<SymbolRefArrayAttr>:$sources,
        OptionalAttr<SymbolRefArrayAttr>:$effects
    );

    let regions = (region SizedRegion<1>:$body);

    let hasCustomAssemblyFormat = 1;
    let hasVerifier = 1;
}

//===----------------------------------------------------------------------===//
// StateOp
//===----------------------------------------------------------------------===//

def LF_StateOp : LF_Op<"state", [
    Symbol,
    HasParent<"ReactorOp">
]> {
    let summary = "A state variable within a reactor";
    
    let description = [{
        Defines a state variable within a reactor. State persists across
        reactions and can be read/written using lf.load and lf.store.
        
        Syntax:
```mlir
        // State with initial value
        lf.state @counter : i32 = 0
        
        // State without initial value
        lf.state @data : i32
```
    }];

    let arguments = (ins 
        SymbolNameAttr:$sym_name,
        TypeAttr:$type,
        OptionalAttr<AnyAttr>:$init
    );

    let hasCustomAssemblyFormat = 1;
}

//===----------------------------------------------------------------------===//
// ActionOp
//===----------------------------------------------------------------------===//

def LF_ActionOp : LF_Op<"action", [
    Symbol,
    HasParent<"ReactorOp">
]> {
    let summary = "An action that can be scheduled";
    
    let description = [{
        Defines an action within a reactor. Actions can be either logical
        or physical, and can optionally carry a value.
        
        Syntax:
```mlir
        // Logical action with payload
        lf.action @a logical : i32
        
        // Physical action without payload
        lf.action @b physical
        
        // Logical action with minimum delay
        lf.action @c logical min_delay = 1000000000 : i32
```
    }];

    let arguments = (ins 
        SymbolNameAttr:$sym_name,
        OptionalAttr<TypeAttr>:$type,
        StrAttr:$kind,
        OptionalAttr<I64Attr>:$min_delay
    );

    let hasCustomAssemblyFormat = 1;
    let hasVerifier = 1;
}

//===----------------------------------------------------------------------===//
// StartupOp
//===----------------------------------------------------------------------===//

def LF_StartupOp : LF_Op<"startup", [Symbol]> {
    let summary = "Declare a startup trigger";
    
    let arguments = (ins 
        SymbolNameAttr:$sym_name
    );

    let assemblyFormat = [{
        $sym_name attr-dict
    }];
}

//===----------------------------------------------------------------------===//
// ShutdownOp
//===----------------------------------------------------------------------===//

def LF_ShutdownOp : LF_Op<"shutdown", [Symbol]> {
    let summary = "Declare a shutdown trigger";
    
    let arguments = (ins 
        SymbolNameAttr:$sym_name
    );

    let assemblyFormat = [{
        $sym_name attr-dict
    }];
}

//===----------------------------------------------------------------------===//
// SetOp - Write to output port (Value-based)
// For output ports that are block arguments
//===----------------------------------------------------------------------===//

def LF_SetOp : LF_Op<"set", [AllTypesMatch<["port", "value"]>]> {
    let summary = "Set the value of an output port";
    
    let description = [{
        Writes a value to an output port. The port is specified as a
        block argument from the reactor signature.
        
        Example:
```mlir
        lf.reactor @Sender() -> (%out: i32) {
            lf.reaction triggers = [@t] effects = [@out] {
                %c = arith.constant 42 : i32
                lf.set %out, %c : i32
                lf.return
            }
        }
```
    }];

    let arguments = (ins 
        AnyType:$port,    
        AnyType:$value    
    );

    let assemblyFormat = [{
        $port `,` $value `:` type($value) attr-dict
    }];
}

//===----------------------------------------------------------------------===//
// LoadOp - Read from state or action (symbol reference)
//===----------------------------------------------------------------------===//

def LF_LoadOp : LF_Op<"load", []> {
    let summary = "Load the value of a state variable or action";
    
    let description = [{
        Reads the current value from a state variable or action.
        For input ports, use the reactor's block arguments directly.
        
        Example:
```mlir
        lf.reaction triggers = [@a] {
            %val = lf.load @count : i32   // read state
            %act = lf.load @a : i32       // read action value
            lf.return
        }
```
    }];

    let arguments = (ins 
        FlatSymbolRefAttr:$ref
    );
    
    let results = (outs AnyType:$result);

    let assemblyFormat = [{
        $ref `:` type($result) attr-dict
    }];

    let hasVerifier = 1;
}

//===----------------------------------------------------------------------===//
// StoreOp - Write to state variable (symbol reference)
//===----------------------------------------------------------------------===//

def LF_StoreOp : LF_Op<"store", []> {
    let summary = "Store a value to a state variable";
    
    let description = [{
        Writes a value to a state variable. Uses symbol reference.
        
        Example:
```mlir
        lf.reaction triggers = [@t] {
            %c = lf.load @count : i32
            %one = arith.constant 1 : i32
            %new = arith.addi %c, %one : i32
            lf.store @count = %new : i32
            lf.return
        }
```
    }];

    let arguments = (ins 
        FlatSymbolRefAttr:$ref,
        AnyType:$value
    );

    let assemblyFormat = [{
        $ref `=` $value `:` type($value) attr-dict
    }];

    let hasVerifier = 1;
}

//===----------------------------------------------------------------------===//
// ScheduleOp
//===----------------------------------------------------------------------===//

def LF_ScheduleOp : LF_Op<"schedule", []> {
    let summary = "Schedule an action";
    
    let arguments = (ins 
        FlatSymbolRefAttr:$action,
        Optional<AnyType>:$value,
        OptionalAttr<I64Attr>:$delay
    );

    let assemblyFormat = [{
        $action (`(` $value^ `:` type($value) `)`)? (`delay` `=` $delay^)? attr-dict
    }];

    let hasVerifier = 1;
}

//===----------------------------------------------------------------------===//
// ReturnOp
//===----------------------------------------------------------------------===//

def LF_ReturnOp : LF_Op<"return", [Terminator]> {
    let summary = "Terminate a reaction body";
    
    let arguments = (ins);

    let assemblyFormat = [{
        attr-dict
    }];
}

//===----------------------------------------------------------------------===//
// ParameterOp
//===----------------------------------------------------------------------===//

def LF_ParameterOp : LF_Op<"parameter", [Symbol]> {
    let summary = "Declare a reactor parameter";
    
    let arguments = (ins 
        SymbolNameAttr:$sym_name,
        TypeAttr:$type,
        OptionalAttr<AnyAttr>:$default_value
    );

    let assemblyFormat = [{
        $sym_name `:` $type (`=` $default_value^)? attr-dict
    }];
}

//===----------------------------------------------------------------------===//
// DelayOp
//===----------------------------------------------------------------------===//

def LF_DelayOp : LF_Op<"delay", []> {
    let summary = "Create a delayed connection";
    
    let arguments = (ins 
        SymbolRefAttr:$source,
        SymbolRefAttr:$destination,
        I64Attr:$after
    );

    let assemblyFormat = [{
        $source `->` $destination `after` `=` $after attr-dict
    }];

    let hasVerifier = 1;
}

//===----------------------------------------------------------------------===//
// GetTimeOp
//===----------------------------------------------------------------------===//

def LF_GetTimeOp : LF_Op<"get_time", []> {
    let summary = "Get the current logical or physical time";
    
    let arguments = (ins 
        DefaultValuedAttr<StrAttr, "\"logical\"">:$time_kind
    );
    
    let results = (outs I64:$time);

    let assemblyFormat = [{
        $time_kind `:` type($time) attr-dict
    }];
}

//===----------------------------------------------------------------------===//
// PrintOp
//===----------------------------------------------------------------------===//

def LF_PrintOp : LF_Op<"print", []> {
    let summary = "Print a value for debugging";

    let arguments = (ins 
        Variadic<AnyType>:$values,
        OptionalAttr<StrAttr>:$format
    );

    let assemblyFormat = [{
        ($format^)? ($values^ `:` type($values))? attr-dict
    }];
}

//===----------------------------------------------------------------------===//
// AssertOp
//===----------------------------------------------------------------------===//

def LF_AssertOp : LF_Op<"assert", []> {
    let summary = "Assert a condition is true";
    
    let arguments = (ins 
        I1:$condition,
        OptionalAttr<StrAttr>:$message
    );

    let assemblyFormat = [{
        $condition (`,` $message^)? attr-dict
    }];
}

//===----------------------------------------------------------------------===//
// LogOp
//===----------------------------------------------------------------------===//

def LF_LogOp : LF_Op<"log", []> {
    let summary = "Log a message with a severity level";
    
    let arguments = (ins 
        StrAttr:$level,
        StrAttr:$message,
        Variadic<AnyType>:$values
    );

    let assemblyFormat = [{
        $level $message ($values^ `:` type($values))? attr-dict
    }];

    let hasVerifier = 1;
}

//===----------------------------------------------------------------------===//
// PresentOp - Check if an input port has a value (Value-based)
//===----------------------------------------------------------------------===//

def LF_PresentOp : LF_Op<"present", []> {
    let summary = "Check if an input port has a value";
    
    let description = [{
        Checks if an input port has a value present.
        The port is a block argument from the reactor signature.
        
        Example:
```mlir
        lf.reactor @Example(%in: i32) -> () {
            lf.reaction triggers = [@in] {
                %has_in = lf.present %in : i32 -> i1
                lf.return
            }
        }
```
    }];

    let arguments = (ins 
        AnyType:$port
    );
    
    let results = (outs I1:$result);

    let assemblyFormat = [{
        $port `:` type($port) `->` type($result) attr-dict
    }];
}

//===----------------------------------------------------------------------===//
// PresentActionOp - Check if an action has a value (symbol-based)
//===----------------------------------------------------------------------===//

def LF_PresentActionOp : LF_Op<"present_action", []> {
    let summary = "Check if an action has a value (symbol reference)";
    
    let arguments = (ins 
        FlatSymbolRefAttr:$action
    );
    
    let results = (outs I1:$result);

    let assemblyFormat = [{
        $action `:` type($result) attr-dict
    }];

    let hasVerifier = 1;
}

//===----------------------------------------------------------------------===//
// CastOp
//===----------------------------------------------------------------------===//

def LF_CastOp : LF_Op<"cast", [Pure]> {
    let summary = "Cast a value to a different type";
    
    let arguments = (ins 
        AnyType:$input
    );
    
    let results = (outs AnyType:$result);

    let assemblyFormat = [{
        $input `:` type($input) `to` type($result) attr-dict
    }];
}

//===----------------------------------------------------------------------===//
// RequestStopOp
//===----------------------------------------------------------------------===//

def LF_RequestStopOp : LF_Op<"request_stop", []> {
    let summary = "Request the runtime to stop execution";
    
    let arguments = (ins);

    let assemblyFormat = [{
        attr-dict
    }];
}

//===----------------------------------------------------------------------===//
// TagOp
//===----------------------------------------------------------------------===//

def LF_TagOp : LF_Op<"tag", []> {
    let summary = "Get the current tag (time and microstep)";
    
    let arguments = (ins);
    
    let results = (outs 
        I64:$time,
        I32:$microstep
    );

    let assemblyFormat = [{
        `:` type($time) `,` type($microstep) attr-dict
    }];
}

//===----------------------------------------------------------------------===//
// ElapsedLogicalOp
//===----------------------------------------------------------------------===//

def LF_ElapsedLogicalOp : LF_Op<"elapsed_logical", []> {
    let summary = "Get the elapsed logical time since startup";
    
    let arguments = (ins);
    
    let results = (outs I64:$elapsed);

    let assemblyFormat = [{
        `:` type($elapsed) attr-dict
    }];
}

//===----------------------------------------------------------------------===//
// ElapsedPhysicalOp
//===----------------------------------------------------------------------===//

def LF_ElapsedPhysicalOp : LF_Op<"elapsed_physical", []> {
    let summary = "Get the elapsed physical time since startup";
    
    let arguments = (ins);
    
    let results = (outs I64:$elapsed);

    let assemblyFormat = [{
        `:` type($elapsed) attr-dict
    }];
}

#endif
