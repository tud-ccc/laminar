#include "laminar/Dialect/QSRIR/IR/QSRIRBase.h"

#include "laminar/Dialect/QSRIR/IR/QSRIROps.h"

using namespace mlir;
using namespace mlir::qsrir;

#include "laminar/Dialect/QSRIR/IR/QSRIRBase.cpp.inc"

void QSRIRDialect::initialize() {
  registerOps();
  registerTypes();
}
