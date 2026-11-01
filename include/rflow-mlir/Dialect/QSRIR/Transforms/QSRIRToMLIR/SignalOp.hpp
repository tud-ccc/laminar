//
// Created by tanneberger on 8/24/26.
//

#include "rflow-mlir/Dialect/QSRIR/Transforms/QSRIRToMLIR/utility.hpp"
#include "mlir/Dialect/Arith/IR/Arith.h"
#include "mlir/Dialect/MemRef/IR/MemRef.h"
#include "mlir/IR/PatternMatch.h"
#include "rflow-mlir/Dialect/QSRIR/IR/QSRIROps.h"

// SignalOp:
// qsrir.signal @sp ->  memref.atomic_rmw addi 1, @<sym>[0]
struct SignalOpLowering : mlir::OpRewritePattern<mlir::qsrir::SignalOp> {
  using OpRewritePattern::OpRewritePattern;

  mlir::LogicalResult matchAndRewrite(mlir::qsrir::SignalOp op, mlir::PatternRewriter& rewriter) const override {
    llvm::StringRef sym = op.getSyncPoint();
    if (sym.empty())
      return mlir::failure();

    auto* ctx = op.getContext();
    mlir::Location loc = op.getLoc();
    auto i32_ty = mlir::IntegerType::get(ctx, 32);

    auto module_op = op->getParentOfType<mlir::ModuleOp>();

    // Debug: log the signal before incrementing the counter.
    emit_debug_sync_call(rewriter, loc, module_op, "__rflow_debug_signal", sym);

    auto ptr = mlir::memref::GetGlobalOp::create(rewriter, loc, sync_point_counter_type(ctx), sym);
    auto c0 = mlir::arith::ConstantIndexOp::create(rewriter, loc, 0);
    auto one = mlir::arith::ConstantOp::create(rewriter, loc, rewriter.getIntegerAttr(i32_ty, 1));
    mlir::memref::AtomicRMWOp::create(rewriter, loc, i32_ty, mlir::arith::AtomicRMWKind::addi, one, ptr,
                                      mlir::ValueRange{c0});

    rewriter.eraseOp(op);
    return mlir::success();
  }
};
