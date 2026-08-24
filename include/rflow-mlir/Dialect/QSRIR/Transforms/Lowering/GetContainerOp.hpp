//
// Created by tanneberger on 8/24/26.
//

// GetContainerOp / GetSyncPointOp:
// Erased once all users have been lowered.
struct GetContainerOp : OpRewritePattern<qsrir::GetContainerOp> {
  using OpRewritePattern::OpRewritePattern;
  LogicalResult matchAndRewrite(qsrir::GetContainerOp op, PatternRewriter& rewriter) const override {
    if (!op->use_empty())
      return failure();
    rewriter.eraseOp(op);
    return success();
  }
};
