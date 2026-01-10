#include "Dialect/lf/IR/LFOps.h"

#include "Dialect/lf/IR/LFDialect.h"
#include "Dialect/lf/IR/LFTypes.h"
#include "mlir/Dialect/Arith/IR/Arith.h"
#include "mlir/IR/Builders.h"
#include "mlir/IR/BuiltinAttributes.h"
#include "mlir/IR/OpImplementation.h"
#include "mlir/IR/Operation.h"
#include "mlir/IR/TypeUtilities.h"

#include <llvm/Support/LogicalResult.h>
#include <mlir/IR/BuiltinTypeInterfaces.h>
#include <mlir/IR/Diagnostics.h>
#include <mlir/IR/DialectRegistry.h>
#include <mlir/IR/ValueRange.h>

using namespace mlir;
using namespace mlir::lf;

#define GET_OP_CLASSES
#include "Dialect/lf/IR/LFOps.cpp.inc"

void LFDialect::registerOps() {
  addOperations<
#define GET_OP_LIST
#include "Dialect/lf/IR/LFOps.cpp.inc"
      >();
}