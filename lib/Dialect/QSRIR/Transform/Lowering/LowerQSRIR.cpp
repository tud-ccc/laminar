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

namespace mlir {
namespace qsrir {

#define GEN_PASS_DEF_LOWERQSRIR
#include "rflow-mlir/Dialect/QSRIR/Transforms/Passes.h.inc"

namespace {

// ─── helpers ────────────────────────────────────────────────────────────────

mlir::MemRefType syncCounterType(mlir::MLIRContext* ctx) {
  return mlir::MemRefType::get({1}, mlir::IntegerType::get(ctx, 32));
}

mlir::MemRefType containerFlagType(mlir::MLIRContext* ctx) {
  return mlir::MemRefType::get({1}, mlir::IntegerType::get(ctx, 1));
}

mlir::MemRefType containerDataType(mlir::Type element_type) { return mlir::MemRefType::get({1}, element_type); }

// getContainer() / getSyncPoint() already return StringRef (tablegen convenience accessor).
llvm::StringRef containerSymOf(mlir::Value val) {
  if (auto op = val.getDefiningOp<qsrir::GetContainerOp>())
    return op.getContainer();
  return {};
}

llvm::StringRef syncSymOf(mlir::Value val) {
  if (auto op = val.getDefiningOp<qsrir::GetSyncPointOp>())
    return op.getSyncPoint();
  return {};
}

// GetContainerOp / GetSyncPointOp:
// Erased once all users have been lowered.
struct GetContainerOpLowering : OpRewritePattern<qsrir::GetContainerOp> {
  using OpRewritePattern::OpRewritePattern;
  LogicalResult matchAndRewrite(qsrir::GetContainerOp op, PatternRewriter& rewriter) const override {
    if (!op->use_empty())
      return failure();
    rewriter.eraseOp(op);
    return success();
  }
};

struct GetSyncPointOpLowering : OpRewritePattern<qsrir::GetSyncPointOp> {
  using OpRewritePattern::OpRewritePattern;
  LogicalResult matchAndRewrite(qsrir::GetSyncPointOp op, PatternRewriter& rewriter) const override {
    if (!op->use_empty())
      return failure();
    rewriter.eraseOp(op);
    return success();
  }
};

// SignalOp:
// qsrir.signal %sp  →  memref.atomic_rmw addi 1, @<sym>[0]
struct SignalOpLowering : OpRewritePattern<qsrir::SignalOp> {
  using OpRewritePattern::OpRewritePattern;

  LogicalResult matchAndRewrite(qsrir::SignalOp op, PatternRewriter& rewriter) const override {
    llvm::StringRef sym = syncSymOf(op.getSyncPoint());
    if (sym.empty())
      return failure();

    auto* ctx = op.getContext();
    mlir::Location loc = op.getLoc();
    auto i32_ty = mlir::IntegerType::get(ctx, 32);

    auto ptr = memref::GetGlobalOp::create(rewriter, loc, syncCounterType(ctx), sym);
    auto c0 = arith::ConstantIndexOp::create(rewriter, loc, 0);
    auto one = arith::ConstantOp::create(rewriter, loc, rewriter.getIntegerAttr(i32_ty, 1));
    memref::AtomicRMWOp::create(rewriter, loc, i32_ty, arith::AtomicRMWKind::addi, one, ptr, mlir::ValueRange{c0});

    rewriter.eraseOp(op);
    return success();
  }
};

// AwaitOp:
// qsrir.await %sp
//   →  scf.while spin-loop: load counter, exit when > 0,
//      then atomically decrement (addi -1).
//
// After this pass, run --convert-scf-to-cf to finish lowering scf.while.
struct AwaitOpLowering : OpRewritePattern<qsrir::AwaitOp> {
  using OpRewritePattern::OpRewritePattern;

  LogicalResult matchAndRewrite(qsrir::AwaitOp op, PatternRewriter& rewriter) const override {
    llvm::StringRef sym = syncSymOf(op.getSyncPoint());
    if (sym.empty())
      return failure();

    auto* ctx = op.getContext();
    mlir::Location loc = op.getLoc();
    auto i32_ty = mlir::IntegerType::get(ctx, 32);

    auto ptr = memref::GetGlobalOp::create(rewriter, loc, syncCounterType(ctx), sym);
    auto c0 = arith::ConstantIndexOp::create(rewriter, loc, 0);
    auto zero = arith::ConstantOp::create(rewriter, loc, rewriter.getIntegerAttr(i32_ty, 0));
    auto neg1 = arith::ConstantOp::create(rewriter, loc, rewriter.getIntegerAttr(i32_ty, -1));

    scf::WhileOp::create(
        rewriter, loc,
        /*resultTypes=*/mlir::TypeRange{},
        /*inits=*/mlir::ValueRange{},
        /*beforeBuilder=*/
        [&](mlir::OpBuilder& b, mlir::Location l, mlir::ValueRange) {
          auto val = memref::LoadOp::create(b, l, ptr, mlir::ValueRange{c0});
          auto gt0 = arith::CmpIOp::create(b, l, arith::CmpIPredicate::sgt, val, zero);
          scf::ConditionOp::create(b, l, gt0, mlir::ValueRange{});
        },
        /*afterBuilder=*/
        [&](mlir::OpBuilder& b, mlir::Location l, mlir::ValueRange) {
          memref::AtomicRMWOp::create(b, l, i32_ty, arith::AtomicRMWKind::addi, neg1, ptr, mlir::ValueRange{c0});
          scf::YieldOp::create(b, l);
        });

    rewriter.eraseOp(op);
    return success();
  }
};

// ─── IsSomeOp ────────────────────────────────────────────────────────────────
//
// %b = qsrir.is_some %container : !qsrir.container<T>
//   →  %flag_ptr = memref.get_global @<sym>_flag : memref<1xi1>
//      %b        = memref.load %flag_ptr[0]
struct IsSomeOpLowering : OpRewritePattern<qsrir::IsSomeOp> {
  using OpRewritePattern::OpRewritePattern;

  LogicalResult matchAndRewrite(qsrir::IsSomeOp op, PatternRewriter& rewriter) const override {
    llvm::StringRef sym = containerSymOf(op.getContainer());
    if (sym.empty())
      return failure();

    auto* ctx = op.getContext();
    mlir::Location loc = op.getLoc();

    auto flag_ptr = memref::GetGlobalOp::create(rewriter, loc, containerFlagType(ctx), (sym + "_flag").str());
    auto c0 = arith::ConstantIndexOp::create(rewriter, loc, 0);
    auto flag = memref::LoadOp::create(rewriter, loc, flag_ptr, mlir::ValueRange{c0});

    rewriter.replaceOp(op, flag.getResult());
    return success();
  }
};

// StoreOp:
//      then memref.store to @<sym>_data[0] and set @<sym>_flag[0] = true.
struct StoreOpLowering : OpRewritePattern<qsrir::StoreOp> {
  using OpRewritePattern::OpRewritePattern;

  LogicalResult matchAndRewrite(qsrir::StoreOp op, PatternRewriter& rewriter) const override {
    (void)rewriter;
    llvm::StringRef sym = containerSymOf(op.getContainer());
    if (sym.empty())
      return failure();

    // TODO: lower qsrir.some / qsrir.none first, then:
    //   %data_ptr = memref.get_global @<sym>_data : memref<1xT>
    //   %flag_ptr = memref.get_global @<sym>_flag : memref<1xi1>
    //   %c0       = arith.constant 0 : index
    //   memref.store %unwrapped_value, %data_ptr[%c0]
    //   %true     = arith.constant true
    //   memref.store %true, %flag_ptr[%c0]
    return failure();
  }
};

// ─── LoadOp ──────────────────────────────────────────────────────────────────
//
// %v = qsrir.load %container : !qsrir.container<T> -> !qsrir.option<T>
//   →  TODO: load from @<sym>_data[0] and wrap into !qsrir.option<T>
//      (requires qsrir.some / qsrir.none lowering or a type converter).
struct LoadOpLowering : OpRewritePattern<qsrir::LoadOp> {
  using OpRewritePattern::OpRewritePattern;

  LogicalResult matchAndRewrite(qsrir::LoadOp op, PatternRewriter& rewriter) const override {
    (void)rewriter;
    llvm::StringRef sym = containerSymOf(op.getContainer());
    if (sym.empty())
      return failure();

    // TODO:
    //   %data_ptr = memref.get_global @<sym>_data : memref<1xT>
    //   %c0       = arith.constant 0 : index
    //   %val      = memref.load %data_ptr[%c0]
    //   rewriter.replaceOpWithNewOp<qsrir::SomeOp>(op, val);
    return failure();
  }
};

// ─── ExecuteOp ───────────────────────────────────────────────────────────────
//
// %r = qsrir.execute @reaction(%a, %b) : (...) -> (...)
//   →  %r = func.call @reaction(%a, %b) : (...) -> (...)
struct ExecuteOpLowering : OpRewritePattern<qsrir::ExecuteOp> {
  using OpRewritePattern::OpRewritePattern;

  LogicalResult matchAndRewrite(qsrir::ExecuteOp op, PatternRewriter& rewriter) const override {
    rewriter.replaceOpWithNewOp<mlir::func::CallOp>(op, op.getReaction(), op.getResultTypes(), op.getInputs());
    return success();
  }
};

// ─── Pass ────────────────────────────────────────────────────────────────────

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
    patterns.add<ExecuteOpLowering, SignalOpLowering, AwaitOpLowering, IsSomeOpLowering, StoreOpLowering,
                 LoadOpLowering, GetContainerOpLowering, GetSyncPointOpLowering>(ctx);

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
