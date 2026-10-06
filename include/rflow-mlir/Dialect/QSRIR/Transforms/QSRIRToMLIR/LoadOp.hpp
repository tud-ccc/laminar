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
//     scf.yield %data_ptr : !llvm.ptr
//   } else {
//     %null = llvm.mlir.zero : !llvm.ptr
//     scf.yield %null : !llvm.ptr
//   }
//
// The result !llvm.ptr encodes Option<T> as a nullable pointer: null means None
// and a non-null pointer (directly into the global data buffer) means Some.
// No copy or alloca is performed — the reaction receives a pointer into the
// container's global storage directly.
struct LoadOpLowering : mlir::OpRewritePattern<mlir::qsrir::LoadOp> {
  using OpRewritePattern::OpRewritePattern;

  mlir::LogicalResult matchAndRewrite(mlir::qsrir::LoadOp op, mlir::PatternRewriter& rewriter) const override {
    llvm::StringRef sym = op.getContainer();
    auto* ctx = op.getContext();
    mlir::Location loc = op.getLoc();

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

    auto if_op =
        mlir::scf::IfOp::create(rewriter, loc, mlir::TypeRange{ptr_ty}, flag.getResult(), /*withElseRegion=*/true);

    // then: yield a pointer directly into the global data buffer — no copy.
    {
      mlir::OpBuilder::InsertionGuard guard(rewriter);
      rewriter.setInsertionPointToStart(&if_op.getThenRegion().front());
      auto data_memref =
          mlir::memref::GetGlobalOp::create(rewriter, loc, containerDataType(elem_ty), (sym + "_data").str());
      auto ptr_as_idx =
          mlir::memref::ExtractAlignedPointerAsIndexOp::create(rewriter, loc, data_memref.getResult());
      auto ptr_i64 = mlir::arith::IndexCastUIOp::create(rewriter, loc, mlir::IntegerType::get(ctx, 64),
                                                        ptr_as_idx.getResult());
      auto ptr = mlir::LLVM::IntToPtrOp::create(rewriter, loc, ptr_ty, ptr_i64.getResult());
      mlir::scf::YieldOp::create(rewriter, loc, mlir::ValueRange{ptr.getResult()});
    }

    // else: yield null pointer.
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
