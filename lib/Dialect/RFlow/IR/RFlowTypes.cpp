/// Implements the rflow dialect type definitions.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@mailbox.tu-dresden.de)

#include "rflow-mlir/Dialect/RFlow/IR/RFlowTypes.h"

#include "mlir/IR/Builders.h"
#include "mlir/IR/DialectImplementation.h"
#include "mlir/IR/OpImplementation.h"
#include "mlir/IR/TypeUtilities.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowBase.h"

#include "llvm/ADT/APFixedPoint.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/TypeSwitch.h"
#include "llvm/Support/ErrorHandling.h"

using namespace mlir;
using namespace mlir::rflow;

#define GET_TYPEDEF_CLASSES
#include "rflow-mlir/Dialect/RFlow/IR/RFlowTypes.cpp.inc"

/// @brief Registers all RFlow type definitions with the dialect.
void RFlowDialect::registerTypes()
{
    addTypes<
#define GET_TYPEDEF_LIST
#include "rflow-mlir/Dialect/RFlow/IR/RFlowTypes.cpp.inc"
        >();
}