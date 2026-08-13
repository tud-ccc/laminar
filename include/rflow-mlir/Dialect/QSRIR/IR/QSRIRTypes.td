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
    let summary = "sync_point for synchronizing two threads";


    let description = [{
        Example:
```mlir
        %out: !qsrir.sync_point
```
    }];
}

def QSRIR_OptionalType : QSRIR_Type<"Option"> {
  let summary = "Optional value type containing T";
    let mnemonic = "option";

  // The contained type parameter (e.g., i32)
  let parameters = (ins "mlir::Type":$elementType);

  // Custom syntax: !mydialect.option<i32>
  let assemblyFormat = "`<` $elementType `>`";
}

#endif // QSRIR_TYPES
