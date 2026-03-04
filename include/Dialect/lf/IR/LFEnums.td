//===- LFEnums.td ------------------------------------------*- tablegen -*-===//
//
// This is the definitions file for the LF dialect enumerations.
//
//===----------------------------------------------------------------------===//

#ifndef LF_ENUMS_TD
#define LF_ENUMS_TD

include "mlir/IR/EnumAttr.td"
include "LFDialect.td"

//===----------------------------------------------------------------------===//
// TimeUnit Enum
//===----------------------------------------------------------------------===//

def LF_TimeUnit : I32EnumAttr<"TimeUnit", "Time unit for Lingua Franca", [
    I32EnumAttrCase<"nsec", 0, "nsec">,
    I32EnumAttrCase<"usec", 1, "usec">,
    I32EnumAttrCase<"msec", 2, "msec">,
    I32EnumAttrCase<"sec",  3, "sec">,
    I32EnumAttrCase<"min",  4, "min">,
    I32EnumAttrCase<"hour", 5, "hour">,
    I32EnumAttrCase<"day",  6, "day">,
    I32EnumAttrCase<"week", 7, "week">
]> {
    let cppNamespace = "::mlir::lf";
    let genSpecializedAttr = 1;
}


def LF_TimeUnitAttr : EnumAttr<LF_Dialect, LF_TimeUnit, "time_unit">;

#endif // LF_ENUMS_TD