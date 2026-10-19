//
// Created by tanneberger on 8/24/26.
//

#include "rflow-mlir/Dialect/QSRIR/Transforms/QSRIRToMLIR/utility.hpp"
#include "mlir/Dialect/Arith/IR/Arith.h"
#include "mlir/Dialect/MemRef/IR/MemRef.h"
#include "mlir/IR/PatternMatch.h"
#include "rflow-mlir/Dialect/QSRIR/IR/QSRIROps.h"

// IsSomeOp:
//
// %b = qsrir.is_some %container : !qsrir.container<T>
//   →  %flag_ptr = memref.get_global @<sym>_flag : memref<1xi1>
//      %b        = memref.load %flag_ptr[0]
struct IsSomeOpLowering : mlir::OpRewritePattern<mlir::qsrir::IsSomeOp> {
  using OpRewritePattern::OpRewritePattern;

  mlir::LogicalResult matchAndRewrite(mlir::qsrir::IsSomeOp op, mlir::PatternRewriter& rewriter) const override {
    llvm::StringRef sym = op.getContainer();

    auto* ctx = op.getContext();
    mlir::Location loc = op.getLoc();

    auto flag_ptr = mlir::memref::GetGlobalOp::create(rewriter, loc, container_flag_type(ctx), (sym + "_flag").str());
    auto c0 = mlir::arith::ConstantIndexOp::create(rewriter, loc, 0);
    auto flag = mlir::memref::LoadOp::create(rewriter, loc, flag_ptr, mlir::ValueRange{c0});

    rewriter.replaceOp(op, flag.getResult());
    return mlir::success();
  }
};
