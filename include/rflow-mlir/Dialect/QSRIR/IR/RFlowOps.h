/// Declaration of the rflow dialect operations.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#pragma once

#include "mlir/IR/Builders.h"
#include "mlir/IR/BuiltinOps.h"
#include "mlir/IR/OpDefinition.h"
#include "mlir/IR/OpImplementation.h"
#include "mlir/Interfaces/CallInterfaces.h"
#include "mlir/Interfaces/ControlFlowInterfaces.h"
#include "mlir/Interfaces/FunctionInterfaces.h"
#include "mlir/Interfaces/InferTypeOpInterface.h"
#include "mlir/Interfaces/SideEffectInterfaces.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowTypes.h"
#include "rflow-mlir/Dialect/RFlow/RFlowEnums.h"

//===- Generated includes -------------------------------------------------===//

#define GET_OP_CLASSES
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h.inc"

//===----------------------------------------------------------------------===//
