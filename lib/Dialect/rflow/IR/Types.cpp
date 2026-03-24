/// Implements the rflow dialect type definitions.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@mailbox.tu-dresden.de)

#include "reactorflow-mlir/Dialect/rflow/IR/Types.h"

#include "mlir/IR/Builders.h"
#include "mlir/IR/DialectImplementation.h"
#include "mlir/IR/OpImplementation.h"
#include "mlir/IR/TypeUtilities.h"
#include "reactorflow-mlir/Dialect/rflow/IR/Dialect.h"

#include "llvm/ADT/APFixedPoint.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/TypeSwitch.h"
#include "llvm/Support/ErrorHandling.h"

using namespace mlir;
using namespace mlir::rflow;

#define GET_TYPEDEF_CLASSES
#include "reactorflow-mlir/Dialect/rflow/IR/Types.cpp.inc"

void RflowDialect::registerTypes()
{
    addTypes<
#define GET_TYPEDEF_LIST
#include "reactorflow-mlir/Dialect/rflow/IR/Types.cpp.inc"
        >();
}