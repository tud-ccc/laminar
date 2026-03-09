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
    I64EnumAttrCase<"nsec", 0, "nsec">,
    I64EnumAttrCase<"usec", 1, "usec">,
    I64EnumAttrCase<"msec", 2, "msec">,
    I64EnumAttrCase<"sec",  3, "sec">,
    I64EnumAttrCase<"min",  4, "min">,
    I64EnumAttrCase<"hour", 5, "hour">,
    I64EnumAttrCase<"day",  6, "day">,
    I64EnumAttrCase<"week", 7, "week">
]> {
    let cppNamespace = "::mlir::rflow";
}

#endif // RFLOW_ENUMS_TD