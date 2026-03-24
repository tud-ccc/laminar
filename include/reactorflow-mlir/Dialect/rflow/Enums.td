//===- Enums.td - rflow dialect enumeration definitions ---*- tablegen -*-===//
//
// Defines all enumeration attributes used by the rflow dialect.
// Each enum is exposed as an I64EnumAttr so that it is stored compactly
// and printed/parsed using its mnemonic string form.
//
//===----------------------------------------------------------------------===//

#ifndef RFLOW_ENUMS_TD
#define RFLOW_ENUMS_TD

include "mlir/IR/EnumAttr.td"
include "reactorflow-mlir/Dialect/rflow/IR/Dialect.td"

//===----------------------------------------------------------------------===//
// TimeUnit
//
// Enumerates the time units accepted by timer trigger declarations.
// Values are stored as nanosecond-scale integers at a lower level; the unit
// is kept as an attribute to preserve the source-level time expression.
//===----------------------------------------------------------------------===//

def Rflow_TimeUnitAttr : I64EnumAttr<"TimeUnit",
        "Time unit for a Lingua Franca time literal", [
    I64EnumAttrCase<"Nanosecond",  0, "nsec">,
    I64EnumAttrCase<"Microsecond", 1, "usec">,
    I64EnumAttrCase<"Millisecond", 2, "msec">,
    I64EnumAttrCase<"Second",      3, "sec">,
    I64EnumAttrCase<"Minute",      4, "min">,
    I64EnumAttrCase<"Hour",        5, "hour">,
    I64EnumAttrCase<"Day",         6, "day">,
    I64EnumAttrCase<"Week",        7, "week">
]> {
    let cppNamespace = "::mlir::rflow";
}

//===----------------------------------------------------------------------===//
// TimeKind
//
// Distinguishes logical time  from physical time (the wall-clock time). 
// Used by time-query operations.
//===----------------------------------------------------------------------===//

def Rflow_TimeKindAttr : I64EnumAttr<"TimeKind",
        "Selects logical or physical time for a time query", [
    I64EnumAttrCase<"logical",  0, "logical">,
    I64EnumAttrCase<"physical", 1, "physical">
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

def Rflow_TriggerKindAttr : I64EnumAttr<"TriggerKind",
        "Kind of a reactor trigger", [
    I64EnumAttrCase<"startup",  0, "startup">,
    I64EnumAttrCase<"timer",    1, "timer">,
    I64EnumAttrCase<"shutdown", 2, "shutdown">
]> {
    let cppNamespace = "::mlir::rflow";
}

//===----------------------------------------------------------------------===//
// TimeQueryKind
//
// Selects the variant of a TimeOp. This enum is used internally by the
// custom parser/printer of TimeOp; the IR stores the kind as a StrAttr
// because the "elapsed logical" / "elapsed physical" cases contain a space
// and cannot be represented as a single I64EnumAttrCase mnemonic.
//===----------------------------------------------------------------------===//

def Rflow_TimeQueryKindAttr : I64EnumAttr<"TimeQueryKind",
        "Kind of a unified time query", [
    I64EnumAttrCase<"Logical",         0, "logical">,
    I64EnumAttrCase<"Physical",        1, "physical">,
    I64EnumAttrCase<"ElapsedLogical",  2, "elapsed_logical">,
    I64EnumAttrCase<"ElapsedPhysical", 3, "elapsed_physical">,
    I64EnumAttrCase<"Tag",             4, "tag">
]> {
    let cppNamespace = "::mlir::rflow";
}

#endif // RFLOW_ENUMS_TD