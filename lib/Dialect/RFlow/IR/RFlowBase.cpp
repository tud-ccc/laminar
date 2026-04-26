/// Implements the rflow dialect registration and initialization.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#include "rflow-mlir/Dialect/RFlow/IR/RFlowBase.h"

#include "rflow-mlir/Dialect/RFlow/IR/RFlowAttributes.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowTypes.h"

using namespace mlir;
using namespace mlir::rflow;

//===- Generated implementation -------------------------------------------===//

#include "rflow-mlir/Dialect/RFlow/IR/RFlowBase.cpp.inc"

//===----------------------------------------------------------------------===//

//===----------------------------------------------------------------------===//
// RFlowDialect
//===----------------------------------------------------------------------===//

/// @brief Initialises the RFlow dialect by registering all ops, types,
///        and attributes.
void RFlowDialect::initialize()
{
    registerOps();
    registerTypes();
    registerAttributes();
}
