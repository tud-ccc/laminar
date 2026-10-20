#include "rflow-mlir/Dialect/QSRIR/IR/QSRIROps.h"
#include "rflow-mlir/Dialect/QSRIR/IR/QSRIRBase.h"

#include "mlir/IR/OpImplementation.h"
#include "mlir/IR/SymbolTable.h"

using namespace mlir;
using namespace mlir::qsrir;

#define GET_OP_CLASSES
#include "rflow-mlir/Dialect/QSRIR/IR/QSRIROps.cpp.inc"

void QSRIRDialect::registerOps() {
  addOperations<
#define GET_OP_LIST
#include "rflow-mlir/Dialect/QSRIR/IR/QSRIROps.cpp.inc"
      >();
}

static LogicalResult verifySyncPointRef(Operation* op, FlatSymbolRefAttr sym) {
  auto* target = SymbolTable::lookupNearestSymbolFrom(op, sym);
  if (!target)
    return op->emitOpError("references unknown symbol '") << sym.getValue() << "'";
  if (!isa<SyncPointOp>(target))
    return op->emitOpError("'") << sym.getValue() << "' must reference a qsrir.sync_point";
  return success();
}

static LogicalResult verifyContainerRef(Operation* op, FlatSymbolRefAttr sym) {
  auto* target = SymbolTable::lookupNearestSymbolFrom(op, sym);
  if (!target)
    return op->emitOpError("references unknown symbol '") << sym.getValue() << "'";
  if (!isa<ContainerOp>(target))
    return op->emitOpError("'") << sym.getValue() << "' must reference a qsrir.container";
  return success();
}

LogicalResult SignalOp::verify() { return verifySyncPointRef(getOperation(), getSyncPointAttr()); }

LogicalResult AwaitOp::verify() { return verifySyncPointRef(getOperation(), getSyncPointAttr()); }

LogicalResult StoreOp::verify() { return verifyContainerRef(getOperation(), getContainerAttr()); }

LogicalResult LoadOp::verify() { return verifyContainerRef(getOperation(), getContainerAttr()); }

LogicalResult UnwrapOp::verify() {
  auto opt_ty = llvm::dyn_cast<OptionType>(getOperation()->getOperand(0).getType());
  if (!opt_ty)
    return emitOpError("operand must be !qsrir.option<T>");
  if (opt_ty.getElementType() != getVal().getType())
    return emitOpError("option element type ")
           << opt_ty.getElementType() << " does not match result type " << getVal().getType();
  return success();
}