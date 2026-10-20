//
// Created by tanneberger on 10/20/26.
//

#include "rflow-mlir/Dialect/QSRIR/Transforms/QSRIRToMLIR/utility.hpp"
#include "mlir/Dialect/Arith/IR/Arith.h"
#include "mlir/Dialect/LLVMIR/LLVMDialect.h"
#include "mlir/Dialect/MemRef/IR/MemRef.h"
#include "mlir/IR/PatternMatch.h"
#include "mlir/IR/SymbolTable.h"
#include "rflow-mlir/Dialect/QSRIR/IR/QSRIROps.h"

// LoadAndUnwrapLowering:
// Source: %v = qsrir.unwrap (qsrir.load @container : -> !qsrir.option<T>) : !qsrir.option<T> -> T
// Target: direct load from @<sym>_data, bypassing the flag check (value asserted present).
//
//   %c0       = arith.constant 0 : index
//   %data_ref = memref.get_global @<sym>_data : memref<1xT_store>
//   %raw      = memref.load %data_ref[%c0]
//   (T == !llvm.ptr: %v = llvm.inttoptr %raw : i64 -> !llvm.ptr)
//   (otherwise:       %v = %raw                               )
//
// Matches only while the UnwrapOp's operand is still !qsrir.option<T>
// (i.e., before LoadOpLowering has fired on the same qsrir.load).
// Uses getOperand(0) rather than getOpt() to avoid the TypedValue cast that
// would abort if the operand type has already been changed to !llvm.ptr.
struct LoadAndUnwrapLowering : mlir::OpRewritePattern<mlir::qsrir::UnwrapOp> {
  using OpRewritePattern::OpRewritePattern;

  mlir::LogicalResult matchAndRewrite(mlir::qsrir::UnwrapOp op, mlir::PatternRewriter& rewriter) const override {
    mlir::Value operand = op.getOperation()->getOperand(0);

    // Only match while the operand is still !qsrir.option<T>.
    if (!mlir::isa<mlir::qsrir::OptionType>(operand.getType()))
      return mlir::failure();

    // Require the value to come directly from a qsrir.load.
    auto load_op = operand.getDefiningOp<mlir::qsrir::LoadOp>();
    if (!load_op)
      return mlir::failure();

    mlir::Type result_ty = op.getVal().getType();
    mlir::Location loc = op.getLoc();
    auto* ctx = op.getContext();
    llvm::StringRef sym = load_op.getContainer();

    auto container_op = mlir::SymbolTable::lookupNearestSymbolFrom<mlir::qsrir::ContainerOp>(
        op->getParentOfType<mlir::ModuleOp>(), mlir::FlatSymbolRefAttr::get(ctx, sym));
    if (!container_op)
      return mlir::failure();
    mlir::Type elem_ty = container_op.getTypeParam();

    auto c0 = mlir::arith::ConstantIndexOp::create(rewriter, loc, 0);
    auto data_ref =
        mlir::memref::GetGlobalOp::create(rewriter, loc, container_data_type(elem_ty), (sym + "_data").str());

    mlir::Value result;
    if (mlir::isa<mlir::LLVM::LLVMPointerType>(elem_ty)) {
      // Container stores !llvm.ptr as i64; load i64 then inttoptr.
      auto i64_ty = mlir::IntegerType::get(ctx, 64);
      auto i64_val =
          mlir::memref::LoadOp::create(rewriter, loc, data_ref.getResult(), mlir::ValueRange{c0.getResult()});
      result = mlir::LLVM::IntToPtrOp::create(rewriter, loc, result_ty, i64_val.getResult()).getResult();
    } else {
      result = mlir::memref::LoadOp::create(rewriter, loc, data_ref.getResult(), mlir::ValueRange{c0.getResult()})
                   .getResult();
    }

    rewriter.replaceOp(op, result);
    if (load_op->use_empty())
      rewriter.eraseOp(load_op);

    return mlir::success();
  }
};
