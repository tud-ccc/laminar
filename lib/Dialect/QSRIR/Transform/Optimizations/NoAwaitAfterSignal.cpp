#include "mlir/Dialect/Func/IR/FuncOps.h"
#include "mlir/Dialect/LLVMIR/LLVMDialect.h"
#include "mlir/IR/BuiltinOps.h"
#include "mlir/Pass/Pass.h"
#include "rflow-mlir/Dialect/QSRIR/IR/QSRIROps.h"
#include "rflow-mlir/Dialect/QSRIR/Transforms/Passes.h"

namespace mlir {
namespace qsrir {

#define GEN_PASS_DEF_NOAWAITAFTERSIGNAL
#include "rflow-mlir/Dialect/QSRIR/Transforms/Passes.h.inc"

namespace {

// Returns true if the sync point name has the form sp_<N>_<N> (same core).
static bool isSelfSync(llvm::StringRef sym_name) {
  if (!sym_name.consume_front("sp_"))
    return false;
  auto [src, dst] = sym_name.split('_');
  return !src.empty() && src == dst;
}

class NoAwaitAfterSignalPass : public impl::NoAwaitAfterSignalBase<NoAwaitAfterSignalPass> {
public:
  void runOnOperation() override {
    auto moduleOp = dyn_cast<mlir::ModuleOp>(getOperation());

    // Collect the names of all intra-thread sync points.
    llvm::SmallDenseSet<llvm::StringRef> self_sync_names;
    moduleOp->walk([&](mlir::qsrir::SyncPointOp sp_op) {
      if (isSelfSync(sp_op.getSymName())) {
        self_sync_names.insert(sp_op.getSymName());
      }
    });

    if (self_sync_names.empty()) {
      return;
    }

    // Erase every signal/await whose get_sync_point names a self-sync.
    llvm::SmallVector<mlir::Operation*> to_erase;
    moduleOp->walk([&](mlir::func::FuncOp func_op) {
      if (!func_op.getSymName().contains("schedule"))
        return;
      for (auto& op : func_op.getBody().front()) {
        if (auto await_op = dyn_cast<qsrir::AwaitOp>(&op)) {
          auto get_sp = await_op.getOperand().getDefiningOp<qsrir::GetSyncPointOp>();
          if (get_sp && self_sync_names.count(get_sp.getSyncPoint())) {
            to_erase.push_back(await_op.getOperation());
          }
        } else if (auto signal_op = dyn_cast<qsrir::SignalOp>(&op)) {
          auto get_sp = signal_op.getOperand().getDefiningOp<qsrir::GetSyncPointOp>();
          if (get_sp && self_sync_names.count(get_sp.getSyncPoint())) {
            to_erase.push_back(signal_op.getOperation());
          }
        }
      }
    });

    for (auto* op : to_erase)
      op->erase();
    // Dead get_sync_point ops are cleaned up by the CSE pass (Pure trait).
    // Dead qsrir.sync_point globals are cleaned up by DeadSyncPoints.
  }
};

} // namespace

std::unique_ptr<Pass> createNoAwaitAfterSignal() { return std::make_unique<NoAwaitAfterSignalPass>(); }

} // namespace qsrir
} // namespace mlir
