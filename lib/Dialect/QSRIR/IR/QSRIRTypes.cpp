#include "rflow-mlir/Dialect/QSRIR/IR/QSRIRTypes.h"
#include "rflow-mlir/Dialect/QSRIR/IR/QSRIRBase.h"
#include "mlir/IR/Builders.h"
#include "mlir/IR/DialectImplementation.h"
#include "mlir/IR/OpImplementation.h"
#include "llvm/ADT/TypeSwitch.h"

#define GET_TYPEDEF_CLASSES
#include "rflow-mlir/Dialect/QSRIR/IR/QSRIRTypes.cpp.inc"

void mlir::qsrir::QSRIRDialect::registerTypes() {
  addTypes<
#define GET_TYPEDEF_LIST
#include "rflow-mlir/Dialect/QSRIR/IR/QSRIRTypes.cpp.inc"
      >();
}
