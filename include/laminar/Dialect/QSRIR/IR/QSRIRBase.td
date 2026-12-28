//===- Dialect.td - qsrir dialect definition ----------------------*- tablegen -*-===//
//
// This is the definitions file for the qsrir dialect.
//
//===----------------------------------------------------------------------===//

#ifndef QSRIR_BASE
#define QSRIR_BASE

include "mlir/IR/BuiltinAttributes.td"
include "mlir/IR/BuiltinTypes.td"
include "mlir/IR/OpBase.td"

def QSRIR_Dialect : Dialect {
    let summary = "Quasi Static Reactor Intermediate Representation";

    let description = [{
        The dialect implements the quasi-static scheduling instructions for the reactor MoC
    }];

    let name = "qsrir";
    let cppNamespace = "::mlir::qsrir";

    let useDefaultTypePrinterParser = 1;

    let extraClassDeclaration = [{
        void registerOps();
        void registerTypes();
    }];
}

// Template for attributes.
class QSRIR_Attr<string name, list<Trait> traits = []>
        : AttrDef<QSRIR_Dialect, name, traits>;
// Template for ops.
class QSRIR_Op<string mnemonic, list<Trait> traits = []>
        : Op<QSRIR_Dialect, mnemonic, traits>;

class QSRIR_Type<string name, list<Trait> traits = []>
        : TypeDef<QSRIR_Dialect, name, traits>;

#endif // QSRIR_BASE
