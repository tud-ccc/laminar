/// Declaration of the rflow dialect attributes.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#ifndef RFLOW_ATTRIBUTES_H
#define RFLOW_ATTRIBUTES_H

#include "mlir/IR/Attributes.h"
#include "mlir/IR/Builders.h"
#include "mlir/IR/DialectImplementation.h"
#include "reactorflow-mlir/Dialect/rflow/Enums.h"

#include "llvm/ADT/TypeSwitch.h"

#define GET_ATTRDEF_CLASSES
#include "reactorflow-mlir/Dialect/rflow/IR/Attributes.h.inc"

#endif // RFLOW_ATTRIBUTES_H