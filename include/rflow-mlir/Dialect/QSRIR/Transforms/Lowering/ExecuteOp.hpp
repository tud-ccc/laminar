//
// Created by tanneberger on 8/24/26.
//

#include "mlir/Dialect/Func/IR/FuncOps.h"
#include "mlir/Dialect/MemRef/IR/MemRef.h"
#include "mlir/IR/BuiltinOps.h"
#include "mlir/IR/PatternMatch.h"
#include "mlir/Pass/Pass.h"
#include "rflow-mlir/Dialect/QSRIR/IR/QSRIROps.h"
#include "rflow-mlir/Dialect/QSRIR/Transforms/Passes.h"

// ExecuteOp:
// Source: %r = qsrir.execute @reaction(%a, %b) : (...) -> (...)
// Target: %r = func.call @reaction(%a, %b) : (...) -> (...)
//
// Result types are derived from the callee's current function signature rather
// than from the execute op's own result types.  This ensures that after the
// reaction-body lowering rewrites signatures from !qsrir.option<T> to !llvm.ptr,
// the func.call gets the updated return types automatically.
struct ExecuteOpLowering : mlir::OpRewritePattern<mlir::qsrir::ExecuteOp> {
  using OpRewritePattern::OpRewritePattern;

  mlir::LogicalResult matchAndRewrite(mlir::qsrir::ExecuteOp op, mlir::PatternRewriter& rewriter) const override {
    auto module = op->getParentOfType<mlir::ModuleOp>();
    auto callee = mlir::SymbolTable::lookupNearestSymbolFrom<mlir::func::FuncOp>(module, op.getReaction());
    if (!callee)
      return mlir::failure();

    mlir::TypeRange result_types = callee.getFunctionType().getResults();
    rewriter.replaceOpWithNewOp<mlir::func::CallOp>(op, op.getReaction(), result_types, op.getInputs());
    return mlir::success();
  }
};
