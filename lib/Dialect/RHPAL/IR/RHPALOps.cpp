#include "laminar/Dialect/RHPAL/IR/RHPALOps.h"

#include "mlir/IR/Matchers.h"

using namespace mlir;
using namespace mlir::rhpal;

#define GET_OP_CLASSES
#include "laminar/Dialect/RHPAL/IR/RHPALOps.cpp.inc"

void RHPALDialect::registerOps() {
  addOperations<
#define GET_OP_LIST
#include "laminar/Dialect/RHPAL/IR/RHPALOps.cpp.inc"
      >();
}

LogicalResult PortalConfigureSizeOp::verify() {
  APInt size;
  // Non-constant sizes are only known at runtime and cannot be checked here.
  if (!matchPattern(getSize(), m_ConstantInt(&size)))
    return success();
  if (!size.isPowerOf2())
    return emitOpError("size must be a power of two, got ") << size.getZExtValue();
  return success();
}
