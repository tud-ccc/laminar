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

def LF_ReactionOp : LF_Op<"reaction", [SingleBlock]> {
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
                %c = arith.constant 42 : i32
                lf.set @out = %c : i32
                lf.return
            }
        }
```
    }];

    let arguments = (ins
        SymbolRefArrayAttr:$triggers,
        OptionalAttr<SymbolRefArrayAttr>:$effects
    );

    let regions = (region SizedRegion<1>:$body);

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

//===----------------------------------------------------------------------===//
// ActionOp
//===----------------------------------------------------------------------===//

def LF_ActionOp : LF_Op<"action", [Symbol]> {
    let summary = "Declare a logical or physical action";
    
    let description = [{
        Declares an action that can be scheduled to trigger reactions
        at a future logical or physical time.
        
        - Logical actions: scheduled relative to logical time
        - Physical actions: scheduled relative to physical time
        
        Example:
```mlir
        lf.reactor @Example {
            lf.action @a : i32 {kind = "logical"}
            lf.action @b : i32 {kind = "physical", min_delay = 1000000}
        }
```
    }];

    let arguments = (ins 
        SymbolNameAttr:$sym_name,
        OptionalAttr<TypeAttr>:$type,
        DefaultValuedAttr<StrAttr, "\"logical\"">:$kind,
        OptionalAttr<I64Attr>:$min_delay
    );

    let assemblyFormat = [{
        $sym_name (`:` $type^)? attr-dict
    }];

    let hasVerifier = 1;
}

//===----------------------------------------------------------------------===//
// StartupOp
//===----------------------------------------------------------------------===//

def LF_StartupOp : LF_Op<"startup", [Symbol]> {
    let summary = "Declare a startup trigger";
    
    let description = [{
        Declares a startup trigger that fires once when the reactor starts.
        Can be used as a trigger in reactions.
        
        Example:
```mlir
        lf.reactor @Example {
            lf.startup @startup_trigger
            lf.reaction triggers = [@startup_trigger] {
            }
        }
```
    }];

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
    
    let description = [{
        Declares a shutdown trigger that fires once when the reactor shuts down.
        Can be used as a trigger in reactions.
        
        Example:
```mlir
        lf.reactor @Example {
            lf.shutdown @shutdown_trigger
            lf.reaction triggers = [@shutdown_trigger] {
            }
        }
```
    }];

    let arguments = (ins 
        SymbolNameAttr:$sym_name
    );

    let assemblyFormat = [{
        $sym_name attr-dict
    }];
}

//===----------------------------------------------------------------------===//
// GetOp
//===----------------------------------------------------------------------===//

def LF_GetOp : LF_Op<"get", []> {
    let summary = "Get the value of an input port";
    
    let description = [{
        Reads the current value from an input port. Used inside reactions.
        
        Example:
```mlir
        lf.reaction triggers = [@in] {
            %val = lf.get @in : i32
        }
```
    }];

    let arguments = (ins 
        FlatSymbolRefAttr:$port
    );
    
    let results = (outs AnyType:$result);

    let assemblyFormat = [{
        $port `:` type($result) attr-dict
    }];

    let hasVerifier = 1;
}

//===----------------------------------------------------------------------===//
// SetOp
//===----------------------------------------------------------------------===//

def LF_SetOp : LF_Op<"set", []> {
    let summary = "Set the value of an output port";
    
    let description = [{
        Writes a value to an output port. Used inside reactions.
        
        Example:
```mlir
        lf.reaction triggers = [@t] effects = [@out] {
            %c = arith.constant 42 : i32
            lf.set @out = %c : i32
        }
```
    }];

    let arguments = (ins 
        FlatSymbolRefAttr:$port,
        AnyType:$value
    );

    let assemblyFormat = [{
        $port `=` $value `:` type($value) attr-dict
    }];

    let hasVerifier = 1;
}

//===----------------------------------------------------------------------===//
// ScheduleOp
//===----------------------------------------------------------------------===//

def LF_ScheduleOp : LF_Op<"schedule", []> {
    let summary = "Schedule an action to trigger at a future time";
    
    let description = [{
        Schedules an action to trigger after a specified delay.
        The delay is in nanoseconds.
        
        Example:
```mlir
        lf.reaction triggers = [@in] effects = [@a] {
            %val = lf.get @in : i32
            lf.schedule @a(%val : i32) delay = 100000000
        }
```
    }];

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
    
    let description = [{
        Terminates a reaction body. This is required as the last operation
        in every reaction.
        
        Example:
```mlir
        lf.reaction triggers = [@t] effects = [@out] {
            %c = arith.constant 42 : i32
            lf.set @out = %c : i32
            lf.return
        }
```
    }];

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
    
    let description = [{
        Declares a parameter for a reactor that can be set when instantiating.
        Parameters are immutable during execution.
        
        Example:
```mlir
        lf.reactor @Delay {
            lf.parameter @delay_time : i64 = 1000000000
        }
```
    }];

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
    
    let description = [{
        Creates a connection with a specified delay. The delay is in nanoseconds.
        This is equivalent to `s.out -> r.in after <delay>` in LF syntax.
        
        Example:
```mlir
        lf.reactor @Main {
            lf.instance @s of @Sender
            lf.instance @r of @Receiver
            lf.delay @s::@out -> @r::@in after = 1000000000
        }
```
    }];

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
    
    let description = [{
        Returns the current logical or physical time in nanoseconds.
        
        Example:
```mlir
        lf.reaction triggers = [@t] {
            %logical = lf.get_time logical : i64
            %physical = lf.get_time physical : i64
            lf.return
        }
```
    }];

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
    
    let description = [{
        Prints a value to the console for debugging purposes.
        Optionally includes a format string.
        
        Example:
```mlir
        lf.reaction triggers = [@t] {
            %val = lf.get @in : i32
            lf.print %val : i32
            lf.print "Value is: " %val : i32
            lf.print "Hello"
            lf.return
        }
```
    }];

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
    
    let description = [{
        Asserts that a condition is true. If the condition is false,
        the program terminates with an error message.
        
        Example:
```mlir
        lf.reaction triggers = [@in] {
            %val = lf.get @in : i32
            %zero = arith.constant 0 : i32
            %cond = arith.cmpi sgt, %val, %zero : i32
            lf.assert %cond, "Value must be positive"
            lf.return
        }
```
    }];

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
    
    let description = [{
        Logs a message with a specified severity level.
        Levels: "debug", "info", "warn", "error"
        
        Example:
```mlir
        lf.reaction triggers = [@t] {
            %val = lf.get @in : i32
            lf.log "info" "Received value" %val : i32
            lf.log "error" "Something went wrong"
            lf.return
        }
```
    }];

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
// PresentOp
//===----------------------------------------------------------------------===//

def LF_PresentOp : LF_Op<"present", []> {
    let summary = "Check if a port or action has a value";
    
    let description = [{
        Returns true if the specified port or action has a value
        at the current logical time. This is essential for checking
        whether an input was triggered.
        
        Example:
```mlir
        lf.reaction triggers = [@in1, @in2] {
            %has_in1 = lf.present @in1 : i1
            %has_in2 = lf.present @in2 : i1
            lf.return
        }
```
    }];

    let arguments = (ins 
        FlatSymbolRefAttr:$port
    );
    
    let results = (outs I1:$result);

    let assemblyFormat = [{
        $port `:` type($result) attr-dict
    }];

    let hasVerifier = 1;
}

//===----------------------------------------------------------------------===//
// CastOp
//===----------------------------------------------------------------------===//

def LF_CastOp : LF_Op<"cast", [Pure]> {
    let summary = "Cast a value to a different type";
    
    let description = [{
        Casts a value from one type to another. Supports integer
        and floating-point conversions.
        
        Example:
```mlir
        lf.reaction triggers = [@t] {
            %i32_val = lf.get @in : i32
            %i64_val = lf.cast %i32_val : i32 to i64
            %f32_val = lf.cast %i32_val : i32 to f32
            lf.return
        }
```
    }];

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
    
    let description = [{
        Requests the Lingua Franca runtime to stop execution.
        The runtime will complete the current logical time step
        before shutting down.
        
        Example:
```mlir
        lf.reaction triggers = [@in] {
            %val = lf.get @in : i32
            %limit = arith.constant 100 : i32
            %done = arith.cmpi sge, %val, %limit : i32
            scf.if %done {
                lf.request_stop
            }
            lf.return
        }
```
    }];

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
    
    let description = [{
        Returns the current tag, which consists of logical time
        and microstep. The tag uniquely identifies a point in
        the logical timeline.
        
        Example:
```mlir
        lf.reaction triggers = [@t] {
            %time, %microstep = lf.tag : i64, i32
            lf.print "Time: " %time : i64
            lf.print "Microstep: " %microstep : i32
            lf.return
        }
```
    }];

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
    
    let description = [{
        Returns the elapsed logical time in nanoseconds since
        the start of execution.
        
        Example:
```mlir
        lf.reaction triggers = [@t] {
            %elapsed = lf.elapsed_logical : i64
            lf.print "Elapsed logical time: " %elapsed : i64
            lf.return
        }
```
    }];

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
    
    let description = [{
        Returns the elapsed physical (wall-clock) time in
        nanoseconds since the start of execution.
        
        Example:
```mlir
        lf.reaction triggers = [@t] {
            %elapsed = lf.elapsed_physical : i64
            lf.print "Elapsed physical time: " %elapsed : i64
            lf.return
        }
```
    }];

    let arguments = (ins);
    
    let results = (outs I64:$elapsed);

    let assemblyFormat = [{
        `:` type($elapsed) attr-dict
    }];
}

#endif 
