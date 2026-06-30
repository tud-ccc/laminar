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
// TimeUnit
//
// Enumerates the time units accepted by timer trigger declarations.
// Values are stored as nanosecond-scale integers at a lower level; the unit
// is kept as an attribute to preserve the source-level time expression.
//===----------------------------------------------------------------------===//

def RFlow_TimeUnitAttr : I32EnumAttr<"TimeUnit",
        "Time unit for a Lingua Franca time literal", [
    I32EnumAttrCase<"Nanosecond",  0, "nsec">,
    I32EnumAttrCase<"Microsecond", 1, "usec">,
    I32EnumAttrCase<"Millisecond", 2, "msec">,
    I32EnumAttrCase<"Second",      3, "sec">,
    I32EnumAttrCase<"Minute",      4, "min">,
    I32EnumAttrCase<"Hour",        5, "hour">,
    I32EnumAttrCase<"Day",         6, "day">,
    I32EnumAttrCase<"Week",        7, "week">
]> {
    let cppNamespace = "::mlir::rflow";
}

//===----------------------------------------------------------------------===//
// TimeKind
//
// Distinguishes logical time  from physical time (the wall-clock time). 
// Used by time-query operations.
//===----------------------------------------------------------------------===//

def RFlow_TimeKindAttr : I32EnumAttr<"TimeKind",
        "Selects logical or physical time for a time query", [
    I32EnumAttrCase<"logical",  0, "logical">,
    I32EnumAttrCase<"physical", 1, "physical">
]> {
    let cppNamespace = "::mlir::rflow";
}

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
// TimeQueryKind
//
// Selects the variant of a TimeOp. This enum is used internally by the
// custom parser/printer of TimeOp; the IR stores the kind as a StrAttr
// because the "elapsed logical" / "elapsed physical" cases contain a space
// and cannot be represented as a single I32EnumAttrCase mnemonic.
//===----------------------------------------------------------------------===//

def RFlow_TimeQueryKindAttr : I32EnumAttr<"TimeQueryKind",
        "Kind of a unified time query", [
    I32EnumAttrCase<"Logical",         0, "logical">,
    I32EnumAttrCase<"Physical",        1, "physical">,
    I32EnumAttrCase<"ElapsedLogical",  2, "elapsed_logical">,
    I32EnumAttrCase<"ElapsedPhysical", 3, "elapsed_physical">,
    I32EnumAttrCase<"Tag",             4, "tag">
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
