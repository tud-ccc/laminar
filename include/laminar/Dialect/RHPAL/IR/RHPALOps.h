/// Declaration of the rhpal dialect operations.
///
/// @file

#pragma once

#include "mlir/IR/Builders.h"
#include "mlir/IR/BuiltinOps.h"
#include "mlir/IR/OpDefinition.h"
#include "mlir/IR/OpImplementation.h"
#include "mlir/Interfaces/SideEffectInterfaces.h"
#include "mlir/Dialect/LLVMIR/LLVMTypes.h"
#include "laminar/Dialect/RHPAL/IR/RHPALBase.h"

//===- Generated includes -------------------------------------------------===//

#define GET_OP_CLASSES
#include "laminar/Dialect/RHPAL/IR/RHPALOps.h.inc"

//===----------------------------------------------------------------------===//
