/// Implements the rflow dialect attribute definitions.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#include "reactorflow-mlir/Dialect/rflow/IR/Attributes.h"

#include "reactorflow-mlir/Dialect/rflow/IR/Dialect.h"

using namespace mlir;
using namespace mlir::rflow;

#define GET_ATTRDEF_CLASSES
#include "reactorflow-mlir/Dialect/rflow/IR/Attributes.cpp.inc"

void RflowDialect::registerAttributes()
{
    addAttributes<
#define GET_ATTRDEF_LIST
#include "reactorflow-mlir/Dialect/rflow/IR/Attributes.cpp.inc"
        >();
}