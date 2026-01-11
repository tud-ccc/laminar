#include "Dialect/lf/IR/LFDialect.h"
#include "Dialect/lf/IR/LFAttributes.h"
#include "Dialect/lf/IR/LFOps.h"
#include "Dialect/lf/IR/LFTypes.h"

using namespace mlir;
using namespace mlir::lf;

#include "Dialect/lf/IR/LFDialect.cpp.inc"

void LFDialect::initialize() {
  registerOps();
  registerTypes();
  registerAttributes();
}
