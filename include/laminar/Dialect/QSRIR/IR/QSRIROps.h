/// Declaration of the qsrir dialect operations.
///
/// @file

#pragma once

#include "mlir/IR/Builders.h"
#include "mlir/IR/BuiltinOps.h"
#include "mlir/IR/OpDefinition.h"
#include "mlir/IR/OpImplementation.h"
#include "mlir/Interfaces/SideEffectInterfaces.h"
#include "laminar/Dialect/QSRIR/IR/QSRIRBase.h"
#include "laminar/Dialect/QSRIR/IR/QSRIRTypes.h"
#include "laminar/Dialect/RFlow/IR/RFlowTypes.h"
#include "laminar/Dialect/RFlow/RFlowEnums.h"

//===- Generated includes -------------------------------------------------===//

#define GET_OP_CLASSES
#include "laminar/Dialect/QSRIR/IR/QSRIROps.h.inc"

//===----------------------------------------------------------------------===//
