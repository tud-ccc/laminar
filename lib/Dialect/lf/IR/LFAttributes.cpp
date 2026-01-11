#include "Dialect/lf/IR/LFAttributes.h"
#include "Dialect/lf/IR/LFDialect.h"

using namespace mlir;
using namespace mlir::lf;

#include "Dialect/lf/IR/LFEnums.cpp.inc"

#define GET_ATTRDEF_CLASSES
#include "Dialect/lf/IR/LFAttributes.cpp.inc"

void LFDialect::registerAttributes() {
  addAttributes<
#define GET_ATTRDEF_LIST
#include "Dialect/lf/IR/LFAttributes.cpp.inc"
      >();
}