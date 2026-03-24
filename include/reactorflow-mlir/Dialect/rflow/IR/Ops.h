/// Declaration of the rflow dialect operations.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#ifndef RFLOW_OPS
#define RFLOW_OPS

#pragma once

#include "mlir/Bytecode/BytecodeOpInterface.h"
#include "mlir/IR/Builders.h"
#include "mlir/IR/BuiltinTypes.h"
#include "mlir/IR/OpDefinition.h"
#include "mlir/IR/OpImplementation.h"
#include "mlir/IR/PatternMatch.h"
#include "mlir/IR/SymbolTable.h"
#include "mlir/Interfaces/SideEffectInterfaces.h"
#include "reactorflow-mlir/Dialect/rflow/Enums.h"
#include "reactorflow-mlir/Dialect/rflow/IR/Types.h"

//===- Generated includes -------------------------------------------------===//

#define GET_OP_CLASSES
#include "reactorflow-mlir/Dialect/rflow/IR/Ops.h.inc"

//===----------------------------------------------------------------------===//

#endif // RFLOW_OPS