#include "Dialect/lf/IR/LFOps.h"
#include "mlir/IR/OpImplementation.h"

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