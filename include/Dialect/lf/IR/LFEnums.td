//===- LFEnums.td ------------------------------------------*- tablegen -*-===//
//
// This is the definitions file for the LF dialect enumerations.
//
//===----------------------------------------------------------------------===//

#ifndef LF_ENUMS_TD
#define LF_ENUMS_TD

include "mlir/IR/EnumAttr.td"

//===----------------------------------------------------------------------===//
// TimeUnit Enum
//===----------------------------------------------------------------------===//

def LF_TimeUnitAttr : I64EnumAttr<"TimeUnit", "Time unit for Lingua Franca", [
    I64EnumAttrCase<"nsec", 0, "nsec">,
    I64EnumAttrCase<"usec", 1, "usec">,
    I64EnumAttrCase<"msec", 2, "msec">,
    I64EnumAttrCase<"sec",  3, "sec">,
    I64EnumAttrCase<"min",  4, "min">
]> {
    let cppNamespace = "::mlir::lf";
}

def LF_TimeUnitDefaultAttr
    : DefaultValuedAttr<LF_TimeUnitAttr, "TimeUnit::nsec">;

#endif // LF_ENUMS_TD