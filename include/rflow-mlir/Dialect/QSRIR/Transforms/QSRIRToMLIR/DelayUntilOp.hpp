//
// Created by tanneberger on 9/3/26.
//

#ifndef RFLOW_MLIR_QSRIRTOMLIRIR_DELAYUNTILOP_HPP
#define RFLOW_MLIR_QSRIRTOMLIRIR_DELAYUNTILOP_HPP

#include "mlir/Dialect/LLVMIR/LLVMDialect.h"
#include "mlir/IR/PatternMatch.h"
#include "rflow-mlir/Dialect/QSRIR/IR/QSRIROps.h"

// DelayUntilOp:
// qsrir.delay_until %time_val, %offset
//   →  llvm.call @__rflow_delay_until(%time_val, %offset)
//
// @__rflow_delay_until(i64, i64) -> void must be supplied by a runtime object
// (e.g. runtime.c).  Both arguments are ABSOLUTE CLOCK_MONOTONIC nanoseconds;
// it sleeps until physical time reaches (time_val + offset).  If the target
// is already past, it returns immediately.
//
// The periodic loop seeds time_val with __rflow_get_physical_start() + phase_offset
// so all cores share the same absolute logical-time base.
struct DelayUntilOpLowering : mlir::OpRewritePattern<mlir::qsrir::DelayUntilOp> {
  using OpRewritePattern::OpRewritePattern;

  static constexpr const char* kRuntimeFn = "__rflow_delay_until";

  mlir::LogicalResult matchAndRewrite(mlir::qsrir::DelayUntilOp op, mlir::PatternRewriter& rewriter) const override {
    auto* ctx = op.getContext();
    mlir::Location loc = op.getLoc();
    auto module_op = op->getParentOfType<mlir::ModuleOp>();

    // Emit the external declaration once at the top of the module.
    if (!module_op.lookupSymbol<mlir::LLVM::LLVMFuncOp>(kRuntimeFn)) {
      auto i64_ty = mlir::IntegerType::get(ctx, 64);
      auto fn_ty = mlir::LLVM::LLVMFunctionType::get(mlir::LLVM::LLVMVoidType::get(ctx), {i64_ty, i64_ty});
      mlir::OpBuilder::InsertionGuard guard(rewriter);
      rewriter.setInsertionPointToStart(module_op.getBody());
      mlir::LLVM::LLVMFuncOp::create(rewriter, module_op.getLoc(), kRuntimeFn, fn_ty, mlir::LLVM::Linkage::External);
    }

    auto fn_op = module_op.lookupSymbol<mlir::LLVM::LLVMFuncOp>(kRuntimeFn);
    mlir::LLVM::CallOp::create(rewriter, loc, fn_op, mlir::ValueRange{op.getTimeVal(), op.getOffset()});
    rewriter.eraseOp(op);
    return mlir::success();
  }
};

#endif // RFLOW_MLIR_QSRIRTOMLIRIR_DELAYUNTILOP_HPP
