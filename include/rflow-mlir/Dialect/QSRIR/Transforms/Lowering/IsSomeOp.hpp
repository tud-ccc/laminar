//
// Created by tanneberger on 8/24/26.
//

#include "rflow-mlir/Dialect/QSRIR/Transforms/Lowering/utility.hpp"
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

// IsSomeOp:
//
// %b = qsrir.is_some %container : !qsrir.container<T>
//   →  %flag_ptr = memref.get_global @<sym>_flag : memref<1xi1>
//      %b        = memref.load %flag_ptr[0]
struct IsSomeOpLowering : mlir::OpRewritePattern<mlir::qsrir::IsSomeOp> {
  using OpRewritePattern::OpRewritePattern;

  mlir::LogicalResult matchAndRewrite(mlir::qsrir::IsSomeOp op, mlir::PatternRewriter& rewriter) const override {
    llvm::StringRef sym = containerSymOf(op.getContainer());
    if (sym.empty())
      return mlir::failure();

    auto* ctx = op.getContext();
    mlir::Location loc = op.getLoc();

    auto flag_ptr = mlir::memref::GetGlobalOp::create(rewriter, loc, containerFlagType(ctx), (sym + "_flag").str());
    auto c0 = mlir::arith::ConstantIndexOp::create(rewriter, loc, 0);
    auto flag = mlir::memref::LoadOp::create(rewriter, loc, flag_ptr, mlir::ValueRange{c0});

    rewriter.replaceOp(op, flag.getResult());
    return mlir::success();
  }
};
