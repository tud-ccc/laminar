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

// StoreOp (pointer-based, used after option-type lowering):
// Source: qsrir.store %ptr -> @container : !llvm.ptr
//
// If ptr is null  -> set flag = false
// If ptr not null -> load value from ptr, write to data global, set flag = true
//
//   %as_int   = llvm.ptrtoint %ptr : !llvm.ptr to i64
//   %zero64   = arith.constant 0 : i64
//   %is_null  = arith.cmpi eq, %as_int, %zero64 : i64
//   %flag_ptr = memref.get_global @<sym>_flag : memref<1xi1>
//   %c0       = arith.constant 0 : index
//   scf.if %is_null {
//     memref.store %false, %flag_ptr[%c0]
//   } else {
//     %val      = llvm.load %ptr : !llvm.ptr -> T
//     %data_ptr = memref.get_global @<sym>_data : memref<1xT>
//     memref.store %val, %data_ptr[%c0]
//     memref.store %true, %flag_ptr[%c0]
//   }
struct StoreOpLowering : mlir::OpRewritePattern<mlir::qsrir::StoreOp> {
  using OpRewritePattern::OpRewritePattern;

  mlir::LogicalResult matchAndRewrite(mlir::qsrir::StoreOp op, mlir::PatternRewriter& rewriter) const override {
    mlir::Value val = op.getValue();

    // Only handle pointer-typed values (after option-type lowering).
    if (!mlir::isa<mlir::LLVM::LLVMPointerType>(val.getType()))
      return mlir::failure();

    auto* ctx = op.getContext();
    mlir::Location loc = op.getLoc();
    llvm::StringRef sym = op.getContainer();

    // Look up the container to get the element type.
    auto sym_ref = mlir::FlatSymbolRefAttr::get(ctx, sym);
    auto container_op = mlir::SymbolTable::lookupNearestSymbolFrom<mlir::qsrir::ContainerOp>(
        op->getParentOfType<mlir::ModuleOp>(), sym_ref);
    if (!container_op)
      return mlir::failure();
    mlir::Type elem_ty = container_op.getTypeParam();

    // Null check: ptrtoint + cmpi eq 0.
    auto i64_ty = mlir::IntegerType::get(ctx, 64);
    auto as_int = mlir::LLVM::PtrToIntOp::create(rewriter, loc, i64_ty, val);
    auto zero64 = mlir::arith::ConstantOp::create(rewriter, loc, rewriter.getIntegerAttr(i64_ty, 0));
    auto is_null = mlir::arith::CmpIOp::create(rewriter, loc, mlir::arith::CmpIPredicate::eq, as_int.getResult(),
                                               zero64.getResult());

    auto c0 = mlir::arith::ConstantIndexOp::create(rewriter, loc, 0);
    auto flag_ptr = mlir::memref::GetGlobalOp::create(rewriter, loc, container_flag_type(ctx), (sym + "_flag").str());

    mlir::scf::IfOp::create(
        rewriter, loc, is_null.getResult(),
        [&](mlir::OpBuilder& b, mlir::Location l) {
          auto false_val = mlir::arith::ConstantOp::create(b, l, rewriter.getBoolAttr(false));
          mlir::memref::StoreOp::create(b, l, false_val.getResult(), flag_ptr.getResult(), mlir::ValueRange{c0});
          mlir::scf::YieldOp::create(b, l);
        },
        [&](mlir::OpBuilder& b, mlir::Location l) {
          auto loaded = mlir::LLVM::LoadOp::create(b, l, elem_ty, val);
          auto data_ptr = mlir::memref::GetGlobalOp::create(b, l, container_data_type(elem_ty), (sym + "_data").str());
          // !llvm.ptr was stored as i64; convert back before writing to the memref global.
          mlir::Value val_to_store = loaded.getResult();
          if (mlir::isa<mlir::LLVM::LLVMPointerType>(elem_ty)) {
            auto i64_ty = mlir::IntegerType::get(b.getContext(), 64);
            val_to_store = mlir::LLVM::PtrToIntOp::create(b, l, i64_ty, val_to_store).getResult();
          }
          mlir::memref::StoreOp::create(b, l, val_to_store, data_ptr.getResult(), mlir::ValueRange{c0});
          auto true_val = mlir::arith::ConstantOp::create(b, l, rewriter.getBoolAttr(true));
          mlir::memref::StoreOp::create(b, l, true_val.getResult(), flag_ptr.getResult(), mlir::ValueRange{c0});
          mlir::scf::YieldOp::create(b, l);
        });

    rewriter.eraseOp(op);
    return mlir::success();
  }
};
