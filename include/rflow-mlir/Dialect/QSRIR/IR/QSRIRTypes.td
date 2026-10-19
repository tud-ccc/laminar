//===- Types.td - rflow dialect type definitions ------------------*- tablegen -*-===//
//
// This is the definitions file for the rflow dialect types.
//
//===----------------------------------------------------------------------===//

#ifndef QSRIR_TYPES
#define QSRIR_TYPES


include "rflow-mlir/Dialect/QSRIR/IR/QSRIRBase.td"
include "rflow-mlir/Dialect/QSRIR/IR/QSRIRAttributes.td"

include "mlir/IR/BuiltinTypes.td"
include "mlir/IR/BuiltinTypeInterfaces.td"
include "mlir/IR/BuiltinAttributes.td"
include "mlir/IR/BuiltinAttributeInterfaces.td"
include "mlir/IR/AttrTypeBase.td"

def QSRIR_ContainerType : QSRIR_Type<"Container", []> {
    let mnemonic = "container";
    let summary = "container type wrapping element type T";

    let parameters = (ins "mlir::Type":$elementType);
    let assemblyFormat = "`<` $elementType `>`";

    let description = [{
        container holds data that should be communicated between two worker threads.

        Example:
```mlir
        %in: !qsrir.container<i32>
```
    }];
}

def QSRIR_SyncPointType : QSRIR_Type<"SyncPoint", []> {
    let mnemonic = "sync_point";
    let summary = "SSA handle to a named sync_point global";

    let description = [{
        Represents a typed reference to a `qsrir.sync_point` global.  Values of
        this type are produced by address-of operations and consumed by
        `qsrir.signal` and `qsrir.await`.  The underlying representation is a
        pointer to an atomic i32 counter.

        Example:
```mlir
        %sp: !qsrir.sync_point
```
    }];
}

def QSRIR_OptionalType : QSRIR_Type<"Option"> {
  let summary = "Optional value type that is either Some(T) or None";
  let mnemonic = "option";

  let description = [{
      Represents a value that may or may not be present, analogous to
      `std::optional<T>`.  Used as the argument and result type for reaction
      function parameters, `qsrir.load`, `qsrir.some`, and `qsrir.none`.

      During lowering to LLVM dialect the type is erased to `!llvm.ptr`: a
      non-null pointer represents `Some(val)` (pointing to stack-allocated
      storage), and a null pointer represents `None`.

      Example:
```mlir
      %x : !qsrir.option<i32>
```
  }];

  let parameters = (ins "mlir::Type":$elementType);
  let assemblyFormat = "`<` $elementType `>`";
}

#endif // QSRIR_TYPES
