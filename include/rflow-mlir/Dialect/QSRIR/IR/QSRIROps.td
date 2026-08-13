#ifndef QSRIR_OPS_TD
#define QSRIR_OPS_TD

include "rflow-mlir/Dialect/QSRIR/IR/QSRIRAttributes.td"
include "rflow-mlir/Dialect/QSRIR/IR/QSRIRTypes.td"
include "rflow-mlir/Dialect/QSRIR/IR/QSRIRBase.td"

include "mlir/IR/OpBase.td"
include "mlir/IR/BuiltinAttributes.td"
include "mlir/IR/OpAsmInterface.td"
include "mlir/IR/SymbolInterfaces.td"
include "mlir/Interfaces/SideEffectInterfaces.td"


def QSRIR_DelayUntilOp : QSRIR_Op<"delay_until", []> {
    let summary = "operation that halts the execution until some physical time is reached";

    let description = [{
        Delays the execution until physical time has reached the specified logical time

        Syntax:
```mlir
        qsrir.delay_until %x, 100ns
```
    }];

    let arguments = (ins
       I64:$time_val,
       I64:$offset
    );

    let assemblyFormat = [{
      $time_val `,` $offset attr-dict
    }];

    let hasVerifier = 1;
}

def QSRIR_ExecuteOp : QSRIR_Op<"execute", []> {
    let summary = "operand that invokes the execution of a reaction";

    let description = [{
        Executes as a reaction

        Syntax:
```mlir
        qsrir.execute %x
```
    }];

    let arguments = (ins
       SymbolRefAttr:$reaction
    );

    let assemblyFormat = [{
      $reaction attr-dict
    }];

    //let hasVerifier = 1;
}


def QSRIR_ContainerOp : QSRIR_Op<"container", []> {
    let summary = "operand that declares a channel, which can be used by two seperate schedules to communicate";

    let description = [{
        Declares a container used to communicate

        Syntax:
```mlir
        @x0 = qsrir.container<float>
```
    }];

    let arguments = (ins TypeAttr:$type_param);

    let results = (outs QSRIR_ContainerType:$res);

    let arguments = (ins
       SymbolRefAttr:$reaction
    );

    //let hasVerifier = 1;
}

def QSRIR_SyncPointOp : QSRIR_Op<"sync_point", []> {
    let summary = "operand that declares a sync_chronisation point between two channels";

    let description = [{
        Declares a channel

        Syntax:
```mlir
        @x0 = qsrir.sync_point
```
    }];

    let results = (outs QSRIR_SyncPointType:$res);

    //let hasVerifier = 1;
}

def QSRIR_SignalOp : QSRIR_Op<"signal", []> {
    let summary = "operand that signal a sync_point so that the otherside can unblock";

    let description = [{
        signals a qsrir.sync_point

        Syntax:
```mlir
        qsrir.signal @x0
```
    }];

    let arguments = (ins
       QSRIR_SyncPointType:$sync_point
    );

    //let hasVerifier = 1;
}


def QSRIR_AwaitOp : QSRIR_Op<"await", []> {
    let summary = "operand that blocks on a sync_block until the other side";

    let description = [{
        waits on a qsrir.sync_point

        Syntax:
```mlir
        qsrir.await @x0
```
    }];

    let arguments = (ins
       QSRIR_SyncPointType:$sync_point
    );

    //let hasVerifier = 1;
}

// Op to create Some(val)
def QSRIR_SomeOp : QSRIR_Op<"some"> {
    let summary = "operand signaling the a option has a value";

    let description = [{
        Syntax:
```mlir
        %x0 = qsrir.some %0 : i32 -> !qsrir.option<i32>
```
    }];
  let arguments = (ins AnyType:$val);
  let results = (outs QSRIR_OptionalType:$res);
  let assemblyFormat = "$val attr-dict `:` type($val) `->` type($res)";
}

// Op to create None
def QSRIR_NoneOp : QSRIR_Op<"none"> {
    let summary = "operand signaling the a option is empty";

    let description = [{
        Syntax:
```mlir
        %x0 = qsrir.none : !qsrir.option<i32>
```
    }];
  let results = (outs QSRIR_OptionalType:$res);
  let assemblyFormat = "`:` type($res) attr-dict";
}

def QSRIR_NeedsExecutionOp : QSRIR_Op<"needs_exec"> {
  let summary = "Operation taking a fixed number of dynamic boolean operands";

  // Takes 0 or more i1 operands
  let arguments = (ins Variadic<I1>:$bool_args);
  let results = (outs I1:$res);

  // Enable custom verification
  let hasVerifier = 1;

  // Syntax: my_ir.needs_exec(%b0, %b1, %b2)
  let assemblyFormat = "`(` $bool_args `)` attr-dict";
}

def QSRIR_IsSomeOp : QSRIR_Op<"is_some"> {
  let summary = "Operation taking a fixed number of dynamic boolean operands";

  // Takes 0 or more i1 operands
  let arguments = (ins Variadic<I1>:$bool_args);

  // Enable custom verification
  let hasVerifier = 1;

  // Syntax: my_ir.bool_op(%b0, %b1, %b2)
  let assemblyFormat = "`(` $bool_args `)` attr-dict";
}

#endif// QSRIR_OPS
