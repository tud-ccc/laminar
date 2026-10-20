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

    llvm::SmallDenseSet<mlir::Operation*> deletable_ops;

    moduleOp->walk([&](mlir::func::FuncOp func_op) {
      // we only inspect methods with these function names, because all other wont hold the schedule
      if (const auto fn_name = func_op.getSymName();
          !(fn_name.contains("startup_") || fn_name.contains("periodic_") || fn_name.contains("shutdown_"))) {
        return;
      }

      llvm::StringMap<mlir::Operation*> pending_signals;

      for (auto& op : func_op.getBody().front()) {
        if (auto await_op = dyn_cast<qsrir::AwaitOp>(&op)) {
          auto it = pending_signals.find(await_op.getSyncPoint());
          if (it != pending_signals.end()) {
            deletable_ops.insert(await_op.getOperation());
            deletable_ops.insert(it->second);
          }
        } else if (auto signal_op = dyn_cast<qsrir::SignalOp>(&op)) {
          pending_signals[signal_op.getSyncPoint()] = signal_op.getOperation();
        } else if (dyn_cast<mlir::scf::IfOp>(&op)) {
          pending_signals.clear();
        }
      }
    });

    for (auto* op : deletable_ops)
      op->erase();
  }
};

} // namespace

std::unique_ptr<Pass> createSignalBeforeAwait() { return std::make_unique<SignalBeforeAwaitPass>(); }

} // namespace qsrir
} // namespace mlir
