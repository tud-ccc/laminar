//
// Created by tanneberger on 8/24/26.
//

#include "mlir/Dialect/Arith/IR/Arith.h"
#include "mlir/IR/PatternMatch.h"
#include "rflow-mlir/Dialect/QSRIR/IR/QSRIROps.h"

// NeedsExecutionOp:
// Source: %r = qsrir.needs_exec(%b0, %b1, ...)
// Target: OR of all bool args; true when no args (unconditional/timer-triggered).
struct NeedsExecLowering : mlir::OpRewritePattern<mlir::qsrir::NeedsExecutionOp> {
  using OpRewritePattern::OpRewritePattern;

  mlir::LogicalResult matchAndRewrite(mlir::qsrir::NeedsExecutionOp op,
                                      mlir::PatternRewriter& rewriter) const override {
    mlir::Location loc = op.getLoc();
    mlir::ValueRange args = op.getBoolArgs();

    if (args.empty()) {
      rewriter.replaceOpWithNewOp<mlir::arith::ConstantOp>(op, rewriter.getBoolAttr(true));
      return mlir::success();
    }

    mlir::Value result = args[0];
    for (std::size_t i = 1; i < args.size(); ++i) {
      result = mlir::arith::OrIOp::create(rewriter, loc, result, args[i]);
    }

    rewriter.replaceOp(op, result);
    return mlir::success();
  }
};