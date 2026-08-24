

#include "rflow-mlir/Dialect/QSRIR/Transforms/Lowering/utility.hpp"
#include "rflow-mlir/Dialect/QSRIR/Transforms/Lowering/ExecuteOp.hpp"
#include "rflow-mlir/Dialect/QSRIR/Transforms/Lowering/AwaitOp.hpp"

#include "mlir/Dialect/Arith/IR/Arith.h"
#include "mlir/Dialect/Func/IR/FuncOps.h"
#include "mlir/Dialect/MemRef/IR/MemRef.h"
#include "mlir/Dialect/SCF/IR/SCF.h"
#include "mlir/IR/BuiltinOps.h"
#include "mlir/IR/PatternMatch.h"
#include "mlir/Pass/Pass.h"
#include "mlir/Transforms/GreedyPatternRewriteDriver.h"
#include "rflow-mlir/Dialect/QSRIR/IR/QSRIROps.h"
#include "rflow-mlir/Dialect/QSRIR/Transforms/Passes.h"
#include "rflow-mlir/Dialect/QSRIR/Transforms/Lowering/IsSomeOp.hpp"
#include "rflow-mlir/Dialect/QSRIR/Transforms/Lowering/LoadOp.hpp"
#include "rflow-mlir/Dialect/QSRIR/Transforms/Lowering/NeedsExecutionOp.hpp"
#include "rflow-mlir/Dialect/QSRIR/Transforms/Lowering/SignalOp.hpp"
#include "rflow-mlir/Dialect/QSRIR/Transforms/Lowering/StoreOp.hpp"

namespace mlir {
namespace qsrir {

#define GEN_PASS_DEF_LOWERQSRIR
#include "rflow-mlir/Dialect/QSRIR/Transforms/Passes.h.inc"

namespace {

class LowerQSRIRPass : public impl::LowerQSRIRBase<LowerQSRIRPass> {
public:
  void runOnOperation() override {
    auto module_op = dyn_cast<mlir::ModuleOp>(getOperation());
    auto* ctx = &getContext();
    mlir::OpBuilder builder(ctx);

    // Phase 1: Eagerly create memref.global declarations for every
    // ContainerOp/SyncPointOp BEFORE patterns run.
    //
    // The greedy rewriter has no SSA edge between GetContainerOp and
    // ContainerOp, so it never re-queues ContainerOp after GetContainerOp is
    // erased.  Creating the globals up-front means every memref.get_global
    // emitted by a use-site pattern finds a valid global immediately.
    // The QSRIR symbol ops stay alive until Phase 3.
    module_op->walk([&](qsrir::ContainerOp op) {
      builder.setInsertionPoint(op);
      mlir::Location loc = op.getLoc();
      llvm::StringRef sym = op.getSymName();
      mlir::Type elem_ty = op.getTypeParam();
      auto vis = builder.getStringAttr("private");

      memref::GlobalOp::create(builder, loc, (sym + "_data").str(), vis, containerDataType(elem_ty),
                               /*initial_value=*/Attribute{},
                               /*constant=*/false, /*alignment=*/IntegerAttr{});

      auto false_attr = mlir::DenseElementsAttr::get(mlir::RankedTensorType::get({1}, mlir::IntegerType::get(ctx, 1)),
                                                     builder.getBoolAttr(false));
      memref::GlobalOp::create(builder, loc, (sym + "_flag").str(), vis, containerFlagType(ctx), false_attr,
                               /*constant=*/false, /*alignment=*/IntegerAttr{});
    });

    // SyncPointOp uses the SAME symbol name for both the qsrir op and the
    // memref.global, so we must erase the qsrir op immediately to avoid a
    // duplicate-symbol error.  GetSyncPointOp refs remain valid because
    // FlatSymbolRefAttr only stores the name string — the memref.global with
    // the same name satisfies the lookup.
    llvm::SmallVector<mlir::Operation*> sync_to_erase;
    module_op->walk([&](qsrir::SyncPointOp op) {
      builder.setInsertionPoint(op);
      mlir::Location loc = op.getLoc();
      llvm::StringRef sym = op.getSymName();

      auto zero_attr = mlir::DenseElementsAttr::get(mlir::RankedTensorType::get({1}, mlir::IntegerType::get(ctx, 32)),
                                                    builder.getI32IntegerAttr(0));
      memref::GlobalOp::create(builder, loc, sym, builder.getStringAttr("private"), syncCounterType(ctx), zero_attr,
                               /*constant=*/false, /*alignment=*/IntegerAttr{});

      sync_to_erase.push_back(op);
    });

    for (auto* op : sync_to_erase)
      op->erase();

    // Phase 2: Lower all use-site QSRIR ops to standard dialects.
    // After each use-site pattern fires, GetContainerOp/GetSyncPointOp become
    // dead (no SSA users) and are erased by their respective patterns.
    mlir::RewritePatternSet patterns(ctx);
    patterns.add<ExecuteOpLowering, NeedsExecLowering, IsSomeOpLowering, LoadOpLowering, AwaitOpLowering,
                 SignalOpLowering, StoreOpLowering>(ctx);
    //            LoadOpLowering, GetContainerOpLowering, GetSyncPointOpLowering>(ctx);

    if (failed(mlir::applyPatternsGreedily(module_op, std::move(patterns))))
      return signalPassFailure();

    // Phase 3: Erase ContainerOp symbols that became fully unused in Phase 2.
    // Symbols still referenced by un-lowered uses (stub StoreOp / LoadOp) are
    // left for a subsequent DeadContainers pass.
    llvm::SmallVector<mlir::Operation*> to_erase;
    module_op->walk([&](qsrir::ContainerOp op) {
      if (mlir::SymbolTable::symbolKnownUseEmpty(op, module_op))
        to_erase.push_back(op);
    });
    for (auto* op : to_erase)
      op->erase();
  }
};

} // namespace

std::unique_ptr<Pass> createLowerQSRIRPass() { return std::make_unique<LowerQSRIRPass>(); }

} // namespace qsrir
} // namespace mlir
