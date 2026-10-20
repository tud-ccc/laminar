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
    let summary = "Suspend execution until physical time reaches base_time + offset nanoseconds";

    let description = [{
        Calls the platform sleep primitive and blocks the current thread until the
        absolute physical time `base_time + offset` nanoseconds has elapsed.

        `base_time` is an absolute nanosecond timestamp (e.g. the start of the
        current hyperperiod iteration).  `offset` is a relative nanosecond
        displacement within that period.  Together they express the target wake-up
        point without requiring the caller to pre-add them.

        Syntax:
```mlir
        qsrir.delay_until %base_time, %offset
```
    }];

    let arguments = (ins
       I64:$time_val,
       I64:$offset
    );

    let assemblyFormat = [{
      $time_val `,` $offset attr-dict
    }];
}

def QSRIR_ExecuteOp : QSRIR_Op<"execute", []> {
    let summary = "Invoke a reaction function with optional-typed inputs and outputs";

    let description = [{
        Calls a named reaction function, passing zero or more !qsrir.option<T>
        values as inputs and returning zero or more !qsrir.option<T> values.
        Modelled after func.call.

        Syntax:
```mlir
        %r0 = qsrir.execute @foo(%a, %b) : (!qsrir.option<i32>, !qsrir.option<i64>) -> !qsrir.option<i32>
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
        Declares a named global container that holds a single optional value of
        the given element type.  The container is lowered to two `memref.global`
        ops: `@<name>_data` (holds the value) and `@<name>_flag` (i1, true when
        a value is present).

        Values are written with `qsrir.store` and read with `qsrir.load` or
        checked with `qsrir.is_some`.

        Syntax:
```mlir
        qsrir.container @c0 : i64
```
    }];

    let arguments = (ins SymbolNameAttr:$sym_name, TypeAttr:$type_param);

    let assemblyFormat = "$sym_name attr-dict `:` $type_param";
}

def QSRIR_SyncPointOp : QSRIR_Op<"sync_point", [Symbol]> {
    let summary = "Global sync-point declaration for inter-thread synchronisation";

    let description = [{
        Declares a named global synchronisation point backed by an atomic i32
        counter initialised to zero.  It is lowered to a single `memref.global`
        with the same symbol name.

        `qsrir.signal` atomically increments the counter; `qsrir.await`
        spin-waits until the counter is positive and then atomically decrements
        it, providing a lightweight binary semaphore between threads.

        Syntax:
```mlir
        qsrir.sync_point @sp0
```
    }];

    let arguments = (ins SymbolNameAttr:$sym_name);

    let assemblyFormat = "$sym_name attr-dict";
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

    let hasVerifier = 1;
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

    let hasVerifier = 1;
}

// Op to create Some(val)
def QSRIR_SomeOp : QSRIR_Op<"some"> {
    let summary = "Wrap a value in an option type, producing Some(val)";

    let description = [{
        Constructs a present optional value from a concrete SSA value.  The
        result type must be `!qsrir.option<T>` where `T` matches the input type.

        During lowering to LLVM dialect this is replaced by an `llvm.alloca` +
        `llvm.store`, and the pointer is passed as the `!llvm.ptr` representation
        of a non-null optional.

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
    let summary = "Produce an absent optional value (None)";

    let description = [{
        Constructs an absent optional value with no underlying data.  The result
        type must be `!qsrir.option<T>`.

        During lowering to LLVM dialect this is replaced by `llvm.mlir.zero`,
        yielding a null `!llvm.ptr` that represents an absent optional at call
        sites.

        Syntax:
```mlir
        %x0 = qsrir.none : !qsrir.option<i32>
```
    }];
  let results = (outs QSRIR_OptionalType:$res);
  let assemblyFormat = "`:` type($res) attr-dict";
}

def QSRIR_NeedsExecutionOp : QSRIR_Op<"needs_exec"> {
  let summary = "Return true if any of the given boolean flags is set";

  let description = [{
      Computes the logical OR of zero or more `i1` operands.  Returns `true`
      (i1 = 1) if at least one operand is true, `false` (i1 = 0) otherwise.

      Used as a guard before a reaction body: each trigger source (timer fires,
      input present, startup/shutdown) contributes one `i1` flag, and the
      reaction is executed only when `needs_exec` is true.

      When called with no operands the result is always `false`.

      Syntax:
```mlir
      %fire = qsrir.needs_exec(%b0, %b1, %b2)
```
  }];

  let arguments = (ins Variadic<I1>:$bool_args);
  let results = (outs I1:$res);

  let assemblyFormat = "`(` $bool_args `)` attr-dict";
}

def QSRIR_IsSomeOp : QSRIR_Op<"is_some"> {
  let summary = "Check if a container holds a present value, returning i1";

  let description = [{
      Reads the boolean flag global associated with a `qsrir.container` and
      returns it as an `i1`.  The result is `true` (1) when a value has been
      stored into the container since it was last cleared, and `false` (0)
      otherwise.

      Lowered to a `memref.load` on the `@<name>_flag` global produced by the
      container declaration.

      Syntax:
```mlir
      %present = qsrir.is_some @c0
```
  }];

  let arguments = (ins FlatSymbolRefAttr:$container);
  let results = (outs I1:$res);

  let assemblyFormat = "$container attr-dict";
}

def QSRIR_StoreOp : QSRIR_Op<"store"> {
    let summary = "Store a value into a container and mark it as present";

    let description = [{
        Writes `value` into the data global of the named `qsrir.container` and
        sets its flag global to `true`, indicating that a present value is
        available for downstream consumers.

        Lowered to a `memref.store` to `@<name>_data` followed by a
        `memref.store true` to `@<name>_flag`.

        Syntax:
```mlir
        qsrir.store %value -> @container : i32
```
    }];

  let arguments = (ins FlatSymbolRefAttr:$container, AnyType:$value);
  let assemblyFormat = "$value `->` $container attr-dict `:` type($value)";
  let hasVerifier = 1;
}

def QSRIR_LoadOp : QSRIR_Op<"load"> {
    let summary = "Load the current value from a container as an optional";

    let description = [{
        Reads from the named `qsrir.container` and returns its value wrapped in
        `!qsrir.option<T>`.  The flag global is checked: if present the data
        global is returned as `Some(val)`; otherwise the result is `None`.

        Lowered to a `memref.load` on `@<name>_flag` followed by an `scf.if`
        that conditionally loads `@<name>_data`.

        Syntax:
```mlir
        %x1 = qsrir.load @container : -> !qsrir.option<i32>
```
    }];

  let arguments = (ins FlatSymbolRefAttr:$container);
  let results = (outs QSRIR_OptionalType:$res);
  let assemblyFormat = "$container attr-dict `:` `->` type($res)";
  let hasVerifier = 1;
}

def QSRIR_UnwrapOp : QSRIR_Op<"unwrap"> {
    let summary = "Unwrap a present optional value, asserting it is Some";

    let description = [{
        Extracts the inner value `T` from a `!qsrir.option<T>`, asserting that
        the value is present (Some).  Behaviour is undefined if the value is None.

        Used to pass the reactor self-pointer (always initialized in the init
        phase) as a plain `!llvm.ptr` to reaction bodies, avoiding the nullable-
        pointer overhead of the full optional calling convention.

        Lowered in Phase 4 (after `qsrir.load` has been lowered to `!llvm.ptr`):
        emits `llvm.load` on the pointer-to-data that `LoadOpLowering` produced,
        with an `inttoptr` for the `!llvm.ptr`-as-i64 case.

        Syntax:
```mlir
        %self = qsrir.unwrap %opt : !qsrir.option<!llvm.ptr> -> !llvm.ptr
```
    }];

  let arguments = (ins QSRIR_OptionalType:$opt);
  let results = (outs AnyType:$val);
  let assemblyFormat = "$opt attr-dict `:` type($opt) `->` type($val)";
  let hasVerifier = 1;
}

#endif// QSRIR_OPS
