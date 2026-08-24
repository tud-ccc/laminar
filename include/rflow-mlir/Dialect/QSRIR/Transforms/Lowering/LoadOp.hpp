//
// Created by tanneberger on 8/24/26.
//

#include "rflow-mlir/Dialect/QSRIR/Transforms/Lowering/utility.hpp"
#include "mlir/Dialect/Arith/IR/Arith.h"
#include "mlir/Dialect/MemRef/IR/MemRef.h"
#include "mlir/IR/PatternMatch.h"
#include "rflow-mlir/Dialect/QSRIR/IR/QSRIROps.h"

// LoadOp:
// Source: %v = qsrir.load %container : !qsrir.container<T> -> !qsrir.option<T>
// Target:
//   %data_ptr = memref.get_global @<sym>_data : memref<1xT>
//   %c0       = arith.constant 0 : index
//   %raw      = memref.load %data_ptr[%c0] : T
//   %v        = qsrir.some %raw : T -> !qsrir.option<T>
//
// The container symbol is resolved via containerSymOf(), which peeks through the
// GetContainerOp defining op — no explicit get_container SSA value is needed here.
// Once all users of the GetContainerOp are lowered it becomes dead and is erased.
struct LoadOpLowering : mlir::OpRewritePattern<mlir::qsrir::LoadOp> {
  using OpRewritePattern::OpRewritePattern;

  mlir::LogicalResult matchAndRewrite(mlir::qsrir::LoadOp op, mlir::PatternRewriter& rewriter) const override {
    llvm::StringRef sym = containerSymOf(op.getContainer());
    if (sym.empty())
      return mlir::failure();

    mlir::Location loc = op.getLoc();
    auto option_type = mlir::cast<mlir::qsrir::OptionType>(op.getType());
    mlir::Type elem_ty = option_type.getElementType();

    auto data_ptr = mlir::memref::GetGlobalOp::create(rewriter, loc, containerDataType(elem_ty), (sym + "_data").str());
    auto c0 = mlir::arith::ConstantIndexOp::create(rewriter, loc, 0);
    auto raw_val = mlir::memref::LoadOp::create(rewriter, loc, data_ptr, mlir::ValueRange{c0});

    rewriter.replaceOpWithNewOp<mlir::qsrir::SomeOp>(op, option_type, raw_val.getResult());
    return mlir::success();
  }
};
