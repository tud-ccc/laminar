//===- Enums.td - rflow dialect enumeration definitions ---*- tablegen -*-===//
//
// Defines all enumeration attributes used by the rflow dialect.
// Each enum is exposed as an I32EnumAttr so that it is stored compactly
// and printed/parsed using its mnemonic string form.
//
//===----------------------------------------------------------------------===//

#ifndef RFLOW_ENUMS_TD
#define RFLOW_ENUMS_TD

include "mlir/IR/EnumAttr.td"

//===----------------------------------------------------------------------===//
// TriggerKind
//
// Selects the kind of a TriggerOp:
//   startup  - fires once at the first logical time step.
//   timer    - fires periodically according to offset and period attributes.
//   shutdown - fires once when the runtime initiates an orderly shutdown.
//===----------------------------------------------------------------------===//

def RFlow_TriggerKindAttr : I32EnumAttr<"TriggerKind",
        "Kind of a reactor trigger", [
    I32EnumAttrCase<"startup",  0, "startup">,
    I32EnumAttrCase<"timer",    1, "timer">,
    I32EnumAttrCase<"shutdown", 2, "shutdown">
]> {
    let cppNamespace = "::mlir::rflow";
}

//===----------------------------------------------------------------------===//
// PreambleEmit
//
// Selects which generated file receives a preamble snippet.
//===----------------------------------------------------------------------===//

def RFlow_PreambleEmitAttr : I32EnumAttr<"PreambleEmit",
        "Selects the generated file for preamble emission", [
    I32EnumAttrCase<"Header", 0, "header">,
    I32EnumAttrCase<"Source", 1, "source">
]> {
    let cppNamespace = "::mlir::rflow";
}

#endif // RFLOW_ENUMS_TD
