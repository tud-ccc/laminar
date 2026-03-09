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