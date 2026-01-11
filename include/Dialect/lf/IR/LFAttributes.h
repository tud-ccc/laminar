#ifndef LF_ATTRIBUTES_H
#define LF_ATTRIBUTES_H

#include "mlir/IR/Attributes.h"
#include "mlir/IR/DialectImplementation.h"

#include "Dialect/lf/IR/LFEnums.h.inc"

#define GET_ATTRDEF_CLASSES
#include "Dialect/lf/IR/LFAttributes.h.inc"

#endif // LF_ATTRIBUTES_H