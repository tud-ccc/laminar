#include "rflow-mlir/Dialect/QSRIR/IR/QSRIRBase.h"

#include "rflow-mlir/Dialect/QSRIR/IR/QSRIROps.h"

using namespace mlir;
using namespace mlir::qsrir;

#include "rflow-mlir/Dialect/QSRIR/IR/QSRIRBase.cpp.inc"

void QSRIRDialect::initialize() {
  registerOps();
  registerTypes();
}
