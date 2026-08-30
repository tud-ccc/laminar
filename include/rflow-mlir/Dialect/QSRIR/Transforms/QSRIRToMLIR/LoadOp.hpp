//
// Created by tanneberger on 8/24/26.
//

#include "rflow-mlir/Dialect/QSRIR/Transforms/QSRIRToMLIR/utility.hpp"
#include "mlir/Dialect/Arith/IR/Arith.h"
#include "mlir/Dialect/LLVMIR/LLVMDialect.h"
#include "mlir/Dialect/MemRef/IR/MemRef.h"
#include "mlir/Dialect/SCF/IR/SCF.h"
#include "mlir/IR/PatternMatch.h"
#include "rflow-mlir/Dialect/QSRIR/IR/QSRIROps.h"

// LoadOp:
// Source: %v = qsrir.load @container : -> !qsrir.option<T>
// Target:
//   %flag_ptr = memref.get_global @<sym>_flag : memref<1xi1>
//   %c0       = arith.constant 0 : index
//   %flag     = memref.load %flag_ptr[%c0]
//   %v        = scf.if %flag -> !llvm.ptr {
//     %data_ptr = memref.get_global @<sym>_data : memref<1xT>
//     %raw      = memref.load %data_ptr[%c0]
//     %one      = llvm.mlir.constant 1 : i64
//     %slot     = llvm.alloca %one x T : (i64) -> !llvm.ptr
//     llvm.store %raw, %slot : T, !llvm.ptr
//     scf.yield %slot : !llvm.ptr
//   } else {
//     %null = llvm.mlir.zero : !llvm.ptr
//     scf.yield %null : !llvm.ptr
//   }
//
// The result !llvm.ptr encodes Option<T> as a nullable pointer: null means None
// and a non-null pointer (to a stack-allocated copy of the value) means Some.
struct LoadOpLowering : mlir::OpRewritePattern<mlir::qsrir::LoadOp> {
  using OpRewritePattern::OpRewritePattern;

  mlir::LogicalResult matchAndRewrite(mlir::qsrir::LoadOp op, mlir::PatternRewriter& rewriter) const override {
    llvm::StringRef sym = op.getContainer();
    auto* ctx = op.getContext();
    mlir::Location loc = op.getLoc();

    // Look up the container to get the element type.
    auto sym_ref = mlir::FlatSymbolRefAttr::get(ctx, sym);
    auto container_op = mlir::SymbolTable::lookupNearestSymbolFrom<mlir::qsrir::ContainerOp>(
        op->getParentOfType<mlir::ModuleOp>(), sym_ref);
    if (!container_op)
      return mlir::failure();
    mlir::Type elem_ty = container_op.getTypeParam();

    auto ptr_ty = mlir::LLVM::LLVMPointerType::get(ctx);
    auto c0 = mlir::arith::ConstantIndexOp::create(rewriter, loc, 0);
    auto flag_ptr = mlir::memref::GetGlobalOp::create(rewriter, loc, containerFlagType(ctx), (sym + "_flag").str());
    auto flag = mlir::memref::LoadOp::create(rewriter, loc, flag_ptr, mlir::ValueRange{c0});

    // scf::IfOp has no create() overload with both TypeRange and builder lambdas,
    // so create the op first then fill the regions manually.
    auto if_op =
        mlir::scf::IfOp::create(rewriter, loc, mlir::TypeRange{ptr_ty}, flag.getResult(), /*withElseRegion=*/true);

    // Fill the then-region: load value, copy to stack, yield pointer.
    {
      mlir::OpBuilder::InsertionGuard guard(rewriter);
      rewriter.setInsertionPointToStart(&if_op.getThenRegion().front());
      auto data_ptr =
          mlir::memref::GetGlobalOp::create(rewriter, loc, containerDataType(elem_ty), (sym + "_data").str());
      auto raw_val = mlir::memref::LoadOp::create(rewriter, loc, data_ptr, mlir::ValueRange{c0});
      auto one = mlir::LLVM::ConstantOp::create(rewriter, loc, mlir::IntegerType::get(ctx, 64), (int64_t)1);
      auto slot = mlir::LLVM::AllocaOp::create(rewriter, loc, ptr_ty, elem_ty, one.getResult());
      mlir::LLVM::StoreOp::create(rewriter, loc, raw_val.getResult(), slot.getResult());
      mlir::scf::YieldOp::create(rewriter, loc, mlir::ValueRange{slot.getResult()});
    }

    // Fill the else-region: yield null pointer.
    {
      mlir::OpBuilder::InsertionGuard guard(rewriter);
      rewriter.setInsertionPointToStart(&if_op.getElseRegion().front());
      auto null = mlir::LLVM::ZeroOp::create(rewriter, loc, ptr_ty);
      mlir::scf::YieldOp::create(rewriter, loc, mlir::ValueRange{null.getResult()});
    }

    rewriter.replaceOp(op, if_op.getResults());
    return mlir::success();
  }
};
