//
// Created by tanneberger on 8/24/26.
//

#include "mlir/IR/PatternMatch.h"
#include "rflow-mlir/Dialect/QSRIR/IR/QSRIROps.h"

// Erased once all users (IsSomeOp) have been lowered.
struct GetContainerOpLowering : mlir::OpRewritePattern<mlir::qsrir::GetContainerOp> {
  using OpRewritePattern::OpRewritePattern;
  mlir::LogicalResult matchAndRewrite(mlir::qsrir::GetContainerOp op, mlir::PatternRewriter& rewriter) const override {
    if (!op->use_empty())
      return mlir::failure();
    rewriter.eraseOp(op);
    return mlir::success();
  }
};
