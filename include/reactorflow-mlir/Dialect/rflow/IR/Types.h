/// Declaration of the rflow dialect types.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#ifndef RFLOW_TYPES_H
#define RFLOW_TYPES_H

#include "mlir/IR/Builders.h"
#include "mlir/IR/DialectImplementation.h"
#include "mlir/IR/Types.h"

#include "llvm/ADT/TypeSwitch.h"

//===- Generated Includes -------------------------------------------------===//

#define GET_TYPEDEF_CLASSES
#include "reactorflow-mlir/Dialect/rflow/IR/Types.h.inc"

//===----------------------------------------------------------------------===//

#endif // RFLOW_TYPES_H