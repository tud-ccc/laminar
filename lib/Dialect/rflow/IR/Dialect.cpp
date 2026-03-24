/// Implements the rflow dialect registration and initialization.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#include "reactorflow-mlir/Dialect/rflow/IR/Dialect.h"

#include "reactorflow-mlir/Dialect/rflow/IR/Attributes.h"
#include "reactorflow-mlir/Dialect/rflow/IR/Ops.h"
#include "reactorflow-mlir/Dialect/rflow/IR/Types.h"

using namespace mlir;
using namespace mlir::rflow;

//===- Generated implementation -------------------------------------------===//

#include "reactorflow-mlir/Dialect/rflow/IR/Dialect.cpp.inc"

//===----------------------------------------------------------------------===//

//===----------------------------------------------------------------------===//
// RflowDialect
//===----------------------------------------------------------------------===//

void RflowDialect::initialize()
{
    registerOps();
    registerTypes();
    registerAttributes();
}
