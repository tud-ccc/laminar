#include "Dialect/lf/IR/LFTypes.h"

#include "Dialect/lf/IR/LFDialect.h"
#include "mlir/IR/Builders.h"
#include "mlir/IR/DialectImplementation.h"
#include "mlir/IR/OpImplementation.h"
#include "mlir/IR/TypeUtilities.h"

#include "llvm/ADT/APFixedPoint.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/TypeSwitch.h"
#include "llvm/Support/ErrorHandling.h"

using namespace mlir;
using namespace mlir::lf;

#define GET_TYPEDEF_CLASSES
#include "Dialect/lf/IR/LFTypes.cpp.inc"

void LFDialect::registerTypes() {
  addTypes<
#define GET_TYPEDEF_LIST
#include "Dialect/lf/IR/LFTypes.cpp.inc"
      >();
}