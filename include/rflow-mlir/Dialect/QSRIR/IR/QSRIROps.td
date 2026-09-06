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
    let summary = "Invoke a reaction function with optional-typed inputs and outputs";

    let description = [{
        Calls a named reaction function, passing zero or more !qsrir.option<T>
        values as inputs and returning zero or more !qsrir.option<T> values.
        Modelled after func.call.

        Syntax:
```mlir
        %r0, %r1 = qsrir.execute @foo(%a, %b) : (!qsrir.option<i32>, !qsrir.option<i64>) -> (!qsrir.option<i32>)
```
    }];

    let arguments = (ins
       SymbolRefAttr:$reaction,
       Variadic<AnyType>:$inputs
    );

    let results = (outs Variadic<AnyType>:$outputs);

    let assemblyFormat = [{
      $reaction `(` $inputs `)` attr-dict `:` functional-type($inputs, results)
    }];
}


def QSRIR_ContainerOp : QSRIR_Op<"container", [Symbol]> {
    let summary = "Global container declaration for inter-thread data sharing";

    let description = [{
        Declares a named global container. Use qsrir.get_container inside
        functions to obtain a typed SSA reference to it.

        Syntax:
```mlir
        qsrir.container @c0 : i64
```
    }];

    let arguments = (ins SymbolNameAttr:$sym_name, TypeAttr:$type_param);

    let assemblyFormat = "$sym_name attr-dict `:` $type_param";
}

def QSRIR_GetContainerOp : QSRIR_Op<"get_container", [Pure]> {
    let summary = "Obtain a typed reference to a named container inside a function";

    let arguments = (ins FlatSymbolRefAttr:$container);
    let results = (outs QSRIR_ContainerType:$res);

    let assemblyFormat = "$container attr-dict `:` type($res)";
}

def QSRIR_SyncPointOp : QSRIR_Op<"sync_point", [Symbol]> {
    let summary = "Global sync-point declaration for inter-thread synchronisation";

    let description = [{
        Declares a named global sync point. Use qsrir.get_sync_point inside
        functions to obtain a typed SSA reference to it.

        Syntax:
```mlir
        qsrir.sync_point @sp0
```
    }];

    let arguments = (ins SymbolNameAttr:$sym_name);

    let assemblyFormat = "$sym_name attr-dict";
}

def QSRIR_GetSyncPointOp : QSRIR_Op<"get_sync_point", [Pure]> {
    let summary = "Obtain a typed reference to a named sync point inside a function";

    let arguments = (ins FlatSymbolRefAttr:$sync_point);
    let results = (outs QSRIR_SyncPointType:$res);

    let assemblyFormat = "$sync_point attr-dict `:` type($res)";
}

def QSRIR_SignalOp : QSRIR_Op<"signal", []> {
    let summary = "signal a sync_point by flat symbol name";

    let description = [{
        Increments the counter of a named qsrir.sync_point.

        Syntax:
```mlir
        qsrir.signal @sp_periodic_0_1
```
    }];

    let arguments = (ins FlatSymbolRefAttr:$sync_point);

    let assemblyFormat = "$sync_point attr-dict";
}


def QSRIR_AwaitOp : QSRIR_Op<"await", []> {
    let summary = "block on a sync_point until it is signalled";

    let description = [{
        Spin-waits until the counter of a named qsrir.sync_point is positive,
        then atomically decrements it.

        Syntax:
```mlir
        qsrir.await @sp_periodic_0_1
```
    }];

    let arguments = (ins FlatSymbolRefAttr:$sync_point);

    let assemblyFormat = "$sync_point attr-dict";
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
  let summary = "Check if a container has a value, returning i1";

  let arguments = (ins FlatSymbolRefAttr:$container);
  let results = (outs I1:$res);

  let hasVerifier = 1;
  let assemblyFormat = "$container attr-dict";
}

def QSRIR_StoreOp : QSRIR_Op<"store"> {
    let summary = "Stores a value inside a container";

    let description = [{
        Syntax:
```mlir
        qsrir.store %x0, %x1
```
    }];

  let arguments = (ins FlatSymbolRefAttr:$container, AnyType:$value);
  let assemblyFormat = "$value `->` $container attr-dict `:` type($value)";
}

def QSRIR_LoadOp : QSRIR_Op<"load"> {
    let summary = "Load a value from a container";

    let description = [{
        Syntax:
```mlir
        %x1 = qsrir.load %x0 : qsrir.container<i1> -> qsrir.option<i1>
```
    }];

  let arguments = (ins FlatSymbolRefAttr:$container);
  let results = (outs QSRIR_OptionalType:$res);
  let assemblyFormat = "$container attr-dict `:` `->` type($res)";
}

#endif// QSRIR_OPS
