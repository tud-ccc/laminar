#include "mlir/Dialect/Func/IR/FuncOps.h"
#include "mlir/Dialect/LLVMIR/LLVMDialect.h"
#include "mlir/Dialect/SCF/IR/SCF.h"
#include "mlir/IR/BuiltinOps.h"
#include "mlir/IR/OperationSupport.h"
#include "mlir/Pass/Pass.h"
#include "rflow-mlir/Dialect/QSRIR/IR/QSRIROps.h"
#include "rflow-mlir/Dialect/QSRIR/Transforms/Passes.h"

namespace mlir {
namespace qsrir {

#define GEN_PASS_DEF_REDUNDANTSIGNALS
#include "rflow-mlir/Dialect/QSRIR/Transforms/Passes.h.inc"

namespace {
class RedundantSignalsPass : public impl::RedundantSignalsBase<RedundantSignalsPass> {
public:
  void runOnOperation() override {
    auto moduleOp = dyn_cast<mlir::ModuleOp>(getOperation());

    llvm::SmallDenseSet<mlir::Operation*> deletable_ops;
    llvm::SmallDenseSet<mlir::Operation*> get_sp_to_erase;

    moduleOp->walk([&](mlir::func::FuncOp func_op) {
      // we only inspect methods with these function names, because all other wont hold the schedule
      if (const auto fn_name = func_op.getSymName();
          !(fn_name.contains("startup_") || fn_name.contains("periodic_") || fn_name.contains("shutdown_"))) {
        return;
      }

      llvm::SmallDenseSet<mlir::Operation*> signal_ops;
      llvm::SmallDenseSet<mlir::Operation*> await_ops;

      auto is_duplicate = [&](const llvm::SmallDenseSet<mlir::Operation*>& collected_ops,
                              mlir::Operation* new_op) -> bool {
        for (auto* op : collected_ops) {
          if (mlir::OperationEquivalence::isEquivalentTo(op, new_op, mlir::OperationEquivalence::IgnoreLocations)) {
            return true;
          }
        }
        return false;
      };

      for (auto& op : func_op.getBody().front()) {
        if (auto await_op = dyn_cast<qsrir::AwaitOp>(&op)) {
          if (is_duplicate(await_ops, await_op.getOperation())) {
            deletable_ops.insert(await_op.getOperation());
          }

          await_ops.insert(await_op.getOperation());
        } else if (auto signal_op = dyn_cast<qsrir::SignalOp>(&op)) {
          if (is_duplicate(signal_ops, signal_op.getOperation())) {
            deletable_ops.insert(signal_op.getOperation());
          }

          signal_ops.insert(signal_op.getOperation());
        } else if (auto executed_op = dyn_cast<mlir::scf::IfOp>(&op)) {
          signal_ops.clear();
          await_ops.clear();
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

std::unique_ptr<Pass> createRedundantSignals() { return std::make_unique<RedundantSignalsPass>(); }

} // namespace qsrir
} // namespace mlir
