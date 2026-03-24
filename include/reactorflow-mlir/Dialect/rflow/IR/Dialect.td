//===- Dialect.td - rflow dialect definition ----------------------*- tablegen -*-===//
//
// This is the definitions file for the rflow dialect.
//
//===----------------------------------------------------------------------===//

#ifndef RFLOW_BASE
#define RFLOW_BASE

include "mlir/IR/BuiltinAttributes.td"
include "mlir/IR/BuiltinTypes.td"
include "mlir/IR/OpBase.td"

def Rflow_Dialect : Dialect {
    let summary = "Reactor Dataflow Dialect";

    let description = [{
        The dialect implements the reactor-based dataflow within MLIR.
    }];

    let name = "rflow";
    let cppNamespace = "::mlir::rflow";

    let useDefaultAttributePrinterParser = 1;
    let useDefaultTypePrinterParser = 1;

    let extraClassDeclaration = [{
        void registerOps();
        void registerTypes();
        void registerAttributes();
    }];
}

// Template for attributes.
class Rflow_Attr<string name, list<Trait> traits = []>
        : AttrDef<Rflow_Dialect, name, traits>;
// Template for ops.
class Rflow_Op<string mnemonic, list<Trait> traits = []>
        : Op<Rflow_Dialect, mnemonic, traits>;
// Template for types.
class Rflow_Type<string name, list<Trait> traits = []>
        : TypeDef<Rflow_Dialect, name, traits>;

#endif // RFLOW_BASE
