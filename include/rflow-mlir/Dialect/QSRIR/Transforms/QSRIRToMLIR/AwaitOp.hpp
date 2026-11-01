//
// Created by tanneberger on 8/24/26.
//

#include "rflow-mlir/Dialect/QSRIR/Transforms/QSRIRToMLIR/utility.hpp"
#include "mlir/Dialect/Arith/IR/Arith.h"
#include "mlir/Dialect/MemRef/IR/MemRef.h"
#include "mlir/Dialect/SCF/IR/SCF.h"
#include "mlir/IR/PatternMatch.h"
#include "mlir/Pass/Pass.h"
#include "rflow-mlir/Dialect/QSRIR/IR/QSRIROps.h"

// AwaitOp:
// qsrir.await @sp
//   ->  scf.while spin-loop: spin while counter <= 0, exit when counter > 0;
//      then atomically decrement (consume the signal).
//
// The spin-check uses atomic_rmw addi 0 (not plain load) so that the loop
// carries Write memory effects and is not eliminated by the greedy rewriter's
// dead-code elimination pass.
struct AwaitOpLowering : mlir::OpRewritePattern<mlir::qsrir::AwaitOp> {
  using OpRewritePattern::OpRewritePattern;

  mlir::LogicalResult matchAndRewrite(mlir::qsrir::AwaitOp op, mlir::PatternRewriter& rewriter) const override {
    llvm::StringRef sym = op.getSyncPoint();
    if (sym.empty())
      return mlir::failure();

    auto* ctx = op.getContext();
    mlir::Location loc = op.getLoc();
    auto i32_ty = mlir::IntegerType::get(ctx, 32);

    auto module_op = op->getParentOfType<mlir::ModuleOp>();

    // Debug: log when we enter the await (before spinning).
    emit_debug_sync_call(rewriter, loc, module_op, "__rflow_debug_await_enter", sym);

    auto ptr = mlir::memref::GetGlobalOp::create(rewriter, loc, sync_point_counter_type(ctx), sym);
    auto c0 = mlir::arith::ConstantIndexOp::create(rewriter, loc, 0);
    auto zero = mlir::arith::ConstantOp::create(rewriter, loc, rewriter.getIntegerAttr(i32_ty, 0));
    auto neg1 = mlir::arith::ConstantOp::create(rewriter, loc, rewriter.getIntegerAttr(i32_ty, -1));

    // Spin while counter <= 0 (no signal); exit when counter > 0 (signal received).
    // Use atomic_rmw addi 0 as an atomic read — it has both Read and Write memory
    // effects, which prevents the greedy rewriter from eliminating this spin loop
    // as dead code (plain memref.load is read-only and gets DCE'd).
    mlir::scf::WhileOp::create(
        rewriter, loc,
        /*resultTypes=*/mlir::TypeRange{},
        /*inits=*/mlir::ValueRange{},
        /*beforeBuilder=*/
        [&](mlir::OpBuilder& b, mlir::Location l, mlir::ValueRange) {
          auto val = mlir::memref::AtomicRMWOp::create(b, l, i32_ty, mlir::arith::AtomicRMWKind::addi, zero, ptr,
                                                       mlir::ValueRange{c0});
          auto lte0 = mlir::arith::CmpIOp::create(b, l, mlir::arith::CmpIPredicate::sle, val, zero);
          mlir::scf::ConditionOp::create(b, l, lte0, mlir::ValueRange{});
        },
        /*afterBuilder=*/
        [&](mlir::OpBuilder& b, mlir::Location l, mlir::ValueRange) { mlir::scf::YieldOp::create(b, l); });

    // Consume the signal by atomically decrementing the counter.
    mlir::memref::AtomicRMWOp::create(rewriter, loc, i32_ty, mlir::arith::AtomicRMWKind::addi, neg1, ptr,
                                      mlir::ValueRange{c0});

    // Debug: log when the await is satisfied.
    emit_debug_sync_call(rewriter, loc, module_op, "__rflow_debug_await_exit", sym);

    rewriter.eraseOp(op);
    return mlir::success();
  }
};
