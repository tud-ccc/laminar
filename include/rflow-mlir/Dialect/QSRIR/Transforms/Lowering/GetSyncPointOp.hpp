//
// Created by tanneberger on 8/24/26.
//

struct GetSyncPointOpLowering : OpRewritePattern<qsrir::GetSyncPointOp> {
  using OpRewritePattern::OpRewritePattern;
  LogicalResult matchAndRewrite(qsrir::GetSyncPointOp op, PatternRewriter& rewriter) const override {
    if (!op->use_empty())
      return failure();
    rewriter.eraseOp(op);
    return success();
  }
};
