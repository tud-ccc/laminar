#include "mlir/Dialect/Func/IR/FuncOps.h"
#include "mlir/Dialect/LLVMIR/LLVMDialect.h"
#include "mlir/IR/BuiltinOps.h"
#include "mlir/Pass/Pass.h"
#include "rflow-mlir/Dialect/QSRIR/IR/QSRIROps.h"
#include "rflow-mlir/Dialect/QSRIR/Transforms/Passes.h"

namespace mlir {
namespace qsrir {

#define GEN_PASS_DEF_DEADSYNCPOINTS
#include "rflow-mlir/Dialect/QSRIR/Transforms/Passes.h.inc"

namespace {
class DeadSyncPointsPass : public impl::DeadSyncPointsBase<DeadSyncPointsPass> {
public:
  void runOnOperation() override {
    auto moduleOp = dyn_cast<mlir::ModuleOp>(getOperation());
    llvm::errs() << "\n====Signal Before Await ===========\n";

    llvm::SmallDenseSet<mlir::Operation*> deletable_ops;

    moduleOp->walk([&](mlir::qsrir::SyncPointOp sync_point_op) {
      if (mlir::SymbolTable::symbolKnownUseEmpty(sync_point_op, moduleOp)) {
        deletable_ops.insert(sync_point_op);
      }
    });

    for (auto* op : deletable_ops) {
      op->erase();
    }
  }
};
} // namespace

std::unique_ptr<Pass> createDeadSyncPoints() { return std::make_unique<DeadSyncPointsPass>(); }

} // namespace qsrir
} // namespace mlir
