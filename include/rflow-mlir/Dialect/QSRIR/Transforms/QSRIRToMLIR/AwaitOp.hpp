//
// Created by tanneberger on 8/24/26.
//

#include "rflow-mlir/Dialect/QSRIR/Transforms/QSRIRToMLIR/utility.hpp"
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

// AwaitOp:
// qsrir.await %sp
//   →  scf.while spin-loop: load counter, exit when > 0,
//      then atomically decrement (addi -1).
//
// After this pass, run --convert-scf-to-cf to finish lowering scf.while.
struct AwaitOpLowering : mlir::OpRewritePattern<mlir::qsrir::AwaitOp> {
  using OpRewritePattern::OpRewritePattern;

  mlir::LogicalResult matchAndRewrite(mlir::qsrir::AwaitOp op, mlir::PatternRewriter& rewriter) const override {
    llvm::StringRef sym = syncSymOf(op.getSyncPoint());
    if (sym.empty())
      return mlir::failure();

    auto* ctx = op.getContext();
    mlir::Location loc = op.getLoc();
    auto i32_ty = mlir::IntegerType::get(ctx, 32);

    auto ptr = mlir::memref::GetGlobalOp::create(rewriter, loc, syncCounterType(ctx), sym);
    auto c0 = mlir::arith::ConstantIndexOp::create(rewriter, loc, 0);
    auto zero = mlir::arith::ConstantOp::create(rewriter, loc, rewriter.getIntegerAttr(i32_ty, 0));
    auto neg1 = mlir::arith::ConstantOp::create(rewriter, loc, rewriter.getIntegerAttr(i32_ty, -1));

    mlir::scf::WhileOp::create(
        rewriter, loc,
        /*resultTypes=*/mlir::TypeRange{},
        /*inits=*/mlir::ValueRange{},
        /*beforeBuilder=*/
        [&](mlir::OpBuilder& b, mlir::Location l, mlir::ValueRange) {
          auto val = mlir::memref::LoadOp::create(b, l, ptr, mlir::ValueRange{c0});
          auto gt0 = mlir::arith::CmpIOp::create(b, l, mlir::arith::CmpIPredicate::sgt, val, zero);
          mlir::scf::ConditionOp::create(b, l, gt0, mlir::ValueRange{});
        },
        /*afterBuilder=*/
        [&](mlir::OpBuilder& b, mlir::Location l, mlir::ValueRange) {
          mlir::memref::AtomicRMWOp::create(b, l, i32_ty, mlir::arith::AtomicRMWKind::addi, neg1, ptr,
                                            mlir::ValueRange{c0});
          mlir::scf::YieldOp::create(b, l);
        });

    rewriter.eraseOp(op);
    return mlir::success();
  }
};
