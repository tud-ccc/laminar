#ifndef LF_OPS_H
#define LF_OPS_H

#include "Dialect/lf/IR/LFDialect.h"
#include "Dialect/lf/IR/LFEnums.h"
#include "Dialect/lf/IR/LFTypes.h"

#include "mlir/Bytecode/BytecodeOpInterface.h"
#include "mlir/IR/Builders.h"
#include "mlir/IR/BuiltinTypes.h"
#include "mlir/IR/OpDefinition.h"
#include "mlir/IR/OpImplementation.h"
#include "mlir/IR/SymbolTable.h"
#include "mlir/Interfaces/SideEffectInterfaces.h"

#define GET_OP_CLASSES
#include "Dialect/lf/IR/LFOps.h.inc"

#endif // LF_OPS_H