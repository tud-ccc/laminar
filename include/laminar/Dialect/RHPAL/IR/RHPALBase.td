//===- Dialect.td - rhpal dialect definition ----------------------*- tablegen -*-===//
//
// This is the definitions file for the rhpal dialect.
//
//===----------------------------------------------------------------------===//

#ifndef RHPAL_BASE
#define RHPAL_BASE

include "mlir/IR/BuiltinAttributes.td"
include "mlir/IR/BuiltinTypes.td"
include "mlir/IR/OpBase.td"

def RHPAL_Dialect : Dialect {
    let summary = "Reactor Hardware Primitive Abstraction Layer";

    let description = [{
        This is an MLIR dialect that provides the exact instructions that our data-flow tiles
        provide. So instruction from this dialect can be one to one mapped into CSR RISC-V Instruction
        that implement the different reactor primitives like data-passing, synchronization, sleeping.
    }];

    let name = "rhpal";
    let cppNamespace = "::mlir::rhpal";

    // Pointer operands use !llvm.ptr, so the LLVM dialect must be loaded to parse them.
    let dependentDialects = ["::mlir::LLVM::LLVMDialect"];

    let extraClassDeclaration = [{
        void registerOps();
    }];
}

// Template for attributes.
class RHPAL_Attr<string name, list<Trait> traits = []>
        : AttrDef<RHPAL_Dialect, name, traits>;
// Template for ops.
class RHPAL_Op<string mnemonic, list<Trait> traits = []>
        : Op<RHPAL_Dialect, mnemonic, traits>;

class RHPAL_Type<string name, list<Trait> traits = []>
        : TypeDef<RHPAL_Dialect, name, traits>;

#endif // RHPAL_BASE
