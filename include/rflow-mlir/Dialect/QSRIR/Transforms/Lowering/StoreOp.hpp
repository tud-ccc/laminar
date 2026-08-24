//
// Created by tanneberger on 8/24/26.
//

#include "rflow-mlir/Dialect/QSRIR/Transforms/Lowering/utility.hpp"
#include "mlir/Dialect/Arith/IR/Arith.h"
#include "mlir/Dialect/MemRef/IR/MemRef.h"
#include "mlir/IR/PatternMatch.h"
#include "rflow-mlir/Dialect/QSRIR/IR/QSRIROps.h"

// StoreOp:
// Source: qsrir.store %value -> %container : !qsrir.option<T>, !qsrir.container<T>
//
// Case qsrir.some %x:
//   %data_ptr = memref.get_global @<sym>_data : memref<1xT>
//   %flag_ptr = memref.get_global @<sym>_flag : memref<1xi1>
//   %c0       = arith.constant 0 : index
//   memref.store %x,    %data_ptr[%c0]
//   memref.store %true, %flag_ptr[%c0]
//
// Case qsrir.none:
//   %flag_ptr = memref.get_global @<sym>_flag : memref<1xi1>
//   %c0       = arith.constant 0 : index
//   memref.store %false, %flag_ptr[%c0]
//
// Values from qsrir.execute results (i.e. cross-reaction outputs) are not yet
// handled here — that requires a type-conversion pass for !qsrir.option<T>.
struct StoreOpLowering : mlir::OpRewritePattern<mlir::qsrir::StoreOp> {
  using OpRewritePattern::OpRewritePattern;

  mlir::LogicalResult matchAndRewrite(mlir::qsrir::StoreOp op, mlir::PatternRewriter& rewriter) const override {
    llvm::StringRef sym = containerSymOf(op.getContainer());
    if (sym.empty())
      return mlir::failure();

    auto* ctx = op.getContext();
    mlir::Location loc = op.getLoc();

    auto c0 = mlir::arith::ConstantIndexOp::create(rewriter, loc, 0);
    auto flag_ptr = mlir::memref::GetGlobalOp::create(rewriter, loc, containerFlagType(ctx), (sym + "_flag").str());

    mlir::Value val = op.getValue();

    if (auto some_op = val.getDefiningOp<mlir::qsrir::SomeOp>()) {
      mlir::Type elem_ty = some_op.getVal().getType();
      auto data_ptr =
          mlir::memref::GetGlobalOp::create(rewriter, loc, containerDataType(elem_ty), (sym + "_data").str());
      mlir::memref::StoreOp::create(rewriter, loc, some_op.getVal(), data_ptr, mlir::ValueRange{c0});
      auto true_val = mlir::arith::ConstantOp::create(rewriter, loc, rewriter.getBoolAttr(true));
      mlir::memref::StoreOp::create(rewriter, loc, true_val, flag_ptr, mlir::ValueRange{c0});
      rewriter.eraseOp(op);
      return mlir::success();
    }

    if (val.getDefiningOp<mlir::qsrir::NoneOp>()) {
      auto false_val = mlir::arith::ConstantOp::create(rewriter, loc, rewriter.getBoolAttr(false));
      mlir::memref::StoreOp::create(rewriter, loc, false_val, flag_ptr, mlir::ValueRange{c0});
      rewriter.eraseOp(op);
      return mlir::success();
    }

    return mlir::failure();
  }
};
