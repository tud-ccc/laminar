#include "mlir/Dialect/Func/IR/FuncOps.h"
#include "mlir/Dialect/LLVMIR/LLVMDialect.h"
#include "mlir/IR/BuiltinOps.h"
#include "mlir/Pass/Pass.h"
#include "rflow-mlir/Dialect/QSRIR/IR/QSRIROps.h"
#include "rflow-mlir/Dialect/QSRIR/Transforms/Passes.h"

#include <mlir/Dialect/ArmSME/IR/ArmSME.h>

namespace mlir {
namespace qsrir {

#define GEN_PASS_DEF_SIGNALBEFOREAWAIT
#include "rflow-mlir/Dialect/QSRIR/Transforms/Passes.h.inc"

namespace {

class SignalBeforeAwaitPass : public impl::SignalBeforeAwaitBase<SignalBeforeAwaitPass> {

  std::map<mlir::Operation*, mlir::Block*> block_map;

public:
  void runOnOperation() override {
    auto moduleOp = dyn_cast<mlir::ModuleOp>(getOperation());
    llvm::errs() << "\n====Signal Before Await ===========\n";

    llvm::SmallDenseSet<mlir::Operation*> deletable_ops;
    llvm::SmallDenseSet<mlir::Operation*> get_sp_to_erase;

    moduleOp->walk([&](mlir::func::FuncOp func_op) {
      if (!func_op.getSymName().contains("schedule")) {
        return;
      }

      llvm::DenseMap<mlir::StringAttr, mlir::Operation*> used_sync_points;

      for (auto& op : func_op.getBody().front()) {
        if (auto await_op = dyn_cast<qsrir::AwaitOp>(&op)) {
          auto operand = llvm::dyn_cast<GetSyncPointOp>(await_op.getOperand().getDefiningOp());
          if (llvm::is_contained(used_sync_points, operand.getSyncPointAttrName())) {
            llvm::errs() << "Signal and Await Op can be removed.\n";

            deletable_ops.insert(await_op);
            deletable_ops.insert(used_sync_points[operand.getSyncPointAttrName()]);
            get_sp_to_erase.insert(operand);
          }
        } else if (auto signal_op = dyn_cast<qsrir::SignalOp>(&op)) {

          auto operand = llvm::dyn_cast<GetSyncPointOp>(signal_op.getOperand().getDefiningOp());
          used_sync_points[operand.getSyncPointAttrName()] = signal_op;
        } else if (auto executed_op = dyn_cast<mlir::scf::IfOp>(&op)) {
          llvm::errs() << "Cleared.\n";
          used_sync_points.clear();
        }
      }
    });

    for (auto* op : deletable_ops) {
      op->erase();
    }

    // Only erase the get_sync_point if nothing else uses its result anymore
    for (auto* op : get_sp_to_erase) {
      if (op->use_empty()) {
        op->erase();
      }
    }
  }
};

} // namespace

std::unique_ptr<Pass> createSignalBeforeAwait() { return std::make_unique<SignalBeforeAwaitPass>(); }

} // namespace qsrir
} // namespace mlir
