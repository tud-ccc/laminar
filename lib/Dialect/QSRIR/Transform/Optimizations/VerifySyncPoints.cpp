#include "mlir/Dialect/Func/IR/FuncOps.h"
#include "mlir/IR/BuiltinOps.h"
#include "mlir/Pass/Pass.h"
#include "rflow-mlir/Dialect/QSRIR/IR/QSRIROps.h"
#include "rflow-mlir/Dialect/QSRIR/Transforms/Passes.h"

namespace mlir {
namespace qsrir {

#define GEN_PASS_DEF_VERIFYSYNCPOINTS
#include "rflow-mlir/Dialect/QSRIR/Transforms/Passes.h.inc"

namespace {
class VerifySyncPointsPass : public impl::VerifySyncPointsBase<VerifySyncPointsPass> {
public:
  void runOnOperation() override {
    auto moduleOp = cast<mlir::ModuleOp>(getOperation());

    llvm::StringMap<int64_t> signal_count;
    llvm::StringMap<int64_t> await_count;

    moduleOp.walk([&](mlir::func::FuncOp func_op) {
      if (const auto fn_name = func_op.getSymName(); !(fn_name.contains("startup_") || fn_name.contains("periodic_") ||
                                                       fn_name.contains("shutdown_") || fn_name.contains("init_")))
        return;

      func_op.walk([&](qsrir::SignalOp op) { signal_count[op.getSyncPoint()]++; });
      func_op.walk([&](qsrir::AwaitOp op) { await_count[op.getSyncPoint()]++; });
    });

    // Collect all declared sync points.
    llvm::SmallVector<std::string> all_sp;
    moduleOp.walk([&](qsrir::SyncPointOp op) { all_sp.push_back(op.getSymName().str()); });
    std::sort(all_sp.begin(), all_sp.end());

    bool any_imbalance = false;
    for (const auto& sp : all_sp) {
      int64_t sigs = signal_count.lookup(sp);
      int64_t awts = await_count.lookup(sp);
      // Backward sync points are pre-seeded with 1 during init so the first periodic
      // iteration is not stalled; they legitimately carry one extra signal permanently.
      bool is_back = llvm::StringRef(sp).ends_with(kBackwardSyncSuffix);
      int64_t expected_surplus = is_back ? 1 : 0;
      if (sigs != awts + expected_surplus) {
        any_imbalance = true;
        llvm::errs() << "[VERIFY] IMBALANCE sync_point=" << sp << " signals=" << sigs << " awaits=" << awts << "\n";
      } else {
        llvm::errs() << "[VERIFY] OK        sync_point=" << sp << " signals=" << sigs << " awaits=" << awts << "\n";
      }
    }

    if (!any_imbalance)
      llvm::errs() << "[VERIFY] All sync points balanced.\n";
  }
};
} // namespace

std::unique_ptr<Pass> createVerifySyncPoints() { return std::make_unique<VerifySyncPointsPass>(); }

} // namespace qsrir
} // namespace mlir
