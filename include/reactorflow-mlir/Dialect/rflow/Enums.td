//===- Enums.td ------------------------------------------*- tablegen -*-===//
//
// This is the definitions file for the LF dialect enumerations.
//
//===----------------------------------------------------------------------===//

#ifndef RFLOW_ENUMS_TD
#define RFLOW_ENUMS_TD

include "mlir/IR/EnumAttr.td"
include "reactorflow-mlir/Dialect/rflow/IR/Dialect.td"

//===----------------------------------------------------------------------===//
// TimeUnit Enum
//===----------------------------------------------------------------------===//

def Rflow_TimeUnitAttr : I64EnumAttr<"TimeUnit", "Time unit for Lingua Franca", [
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
// TimeKind Enum
//===----------------------------------------------------------------------===//

def Rflow_TimeKindAttr : I64EnumAttr<"TimeKind", "Logical or physical time", [
    I64EnumAttrCase<"logical",  0, "logical">,
    I64EnumAttrCase<"physical", 1, "physical">
]> {
    let cppNamespace = "::mlir::rflow";
}
//===----------------------------------------------------------------------===//
// TriggerKind Enum
//===----------------------------------------------------------------------===//

def Rflow_TriggerKindAttr : I64EnumAttr<"TriggerKind", "Kind of reactor trigger", [
    I64EnumAttrCase<"startup",  0, "startup">,
    I64EnumAttrCase<"timer",    1, "timer">,
    I64EnumAttrCase<"shutdown", 2, "shutdown">
]> {
    let cppNamespace = "::mlir::rflow";
}

//===----------------------------------------------------------------------===//
// TimeQueryKind Enum
//===----------------------------------------------------------------------===//

def Rflow_TimeQueryKindAttr : I64EnumAttr<"TimeQueryKind", "Kind of time query", [
    I64EnumAttrCase<"Logical",          0, "logical">,
    I64EnumAttrCase<"Physical",         1, "physical">,
    I64EnumAttrCase<"ElapsedLogical",   2, "elapsed logical">,
    I64EnumAttrCase<"ElapsedPhysical",  3, "elapsed physical">,
    I64EnumAttrCase<"Tag",              4, "tag">
]> {
    let cppNamespace = "::mlir::rflow";
}

#endif // RFLOW_ENUMS_TD