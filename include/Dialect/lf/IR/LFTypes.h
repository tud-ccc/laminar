#ifndef LF_TYPES_H
#define LF_TYPES_H

#include "mlir/IR/Builders.h"
#include "mlir/IR/DialectImplementation.h"
#include "mlir/IR/Types.h"
#include "llvm/ADT/TypeSwitch.h"

#define GET_TYPEDEF_CLASSES
#include "Dialect/lf/IR/LFTypes.h.inc"

#endif // LF_TYPES_H