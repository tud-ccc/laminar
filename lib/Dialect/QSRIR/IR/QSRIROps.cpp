#include "rflow-mlir/Dialect/QSRIR/IR/QSRIROps.h"
#include "rflow-mlir/Dialect/QSRIR/IR/QSRIRBase.h"

#include "mlir/IR/OpImplementation.h"

using namespace mlir;
using namespace mlir::qsrir;

static ParseResult parseTimeOffset(OpAsmParser& parser, IntegerAttr& offsetAttr) {
  // TODO: Implement custom time offset parsing.
  return parser.parseAttribute(offsetAttr);
}

static void printTimeOffset(OpAsmPrinter& printer, Operation* op, IntegerAttr offsetAttr) {
  // TODO: Implement custom time offset printing.
  printer.printAttribute(offsetAttr);
}

#define GET_OP_CLASSES
#include "rflow-mlir/Dialect/QSRIR/IR/QSRIROps.cpp.inc"

void QSRIRDialect::registerOps() {
  addOperations<
#define GET_OP_LIST
#include "rflow-mlir/Dialect/QSRIR/IR/QSRIROps.cpp.inc"
      >();
}

LogicalResult DelayUntilOp::verify() { return success(); }

LogicalResult WaitUntilLessOp::verify() { return success(); }

LogicalResult WaitUntilGreaterOp::verify() { return success(); }
