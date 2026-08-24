//
// Created by tanneberger on 8/24/26.
//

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

// ExecuteOp:
// Source: %r = qsrir.execute @reaction(%a, %b) : (...) -> (...)
// Target: %r = func.call @reaction(%a, %b) : (...) -> (...)
struct ExecuteOpLowering : mlir::OpRewritePattern<mlir::qsrir::ExecuteOp> {
  using OpRewritePattern::OpRewritePattern;

  mlir::LogicalResult matchAndRewrite(mlir::qsrir::ExecuteOp op, mlir::PatternRewriter& rewriter) const override {
    llvm::errs() << "Found ExecuteOp\n";
    llvm::errs() << "num inputs: " << op.getInputs().size();
    rewriter.replaceOpWithNewOp<mlir::func::CallOp>(op, op.getReaction(), op.getResultTypes(), op.getInputs());
    return mlir::success();
  }
};