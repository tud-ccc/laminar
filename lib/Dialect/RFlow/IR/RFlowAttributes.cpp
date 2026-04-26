/// Implements the rflow dialect attribute definitions.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#include "rflow-mlir/Dialect/RFlow/IR/RFlowAttributes.h"

#include "mlir/IR/Builders.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowBase.h"

#include "llvm/ADT/TypeSwitch.h"

using namespace mlir;
using namespace mlir::rflow;

#define GET_ATTRDEF_CLASSES
#include "rflow-mlir/Dialect/RFlow/IR/RFlowAttributes.cpp.inc"

/// @brief Registers all RFlow attribute definitions with the dialect.
void RFlowDialect::registerAttributes()
{
    addAttributes<
#define GET_ATTRDEF_LIST
#include "rflow-mlir/Dialect/RFlow/IR/RFlowAttributes.cpp.inc"
        >();
}