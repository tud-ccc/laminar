//
// Created by tanneberger on 8/24/26.
//

#ifndef RFLOW_MLIR_UTILITY_HPP
#define RFLOW_MLIR_UTILITY_HPP

#include "mlir/Dialect/Arith/IR/Arith.h"
#include "mlir/Dialect/Func/IR/FuncOps.h"
#include "mlir/Dialect/LLVMIR/LLVMDialect.h"
#include "mlir/Dialect/MemRef/IR/MemRef.h"
#include "mlir/Dialect/SCF/IR/SCF.h"
#include "mlir/IR/BuiltinOps.h"
#include "mlir/IR/PatternMatch.h"
#include "mlir/Pass/Pass.h"
#include "mlir/Transforms/GreedyPatternRewriteDriver.h"
#include "rflow-mlir/Dialect/QSRIR/IR/QSRIROps.h"
#include "rflow-mlir/Dialect/QSRIR/Transforms/Passes.h"

mlir::MemRefType syncCounterType(mlir::MLIRContext* ctx) {
  return mlir::MemRefType::get({1}, mlir::IntegerType::get(ctx, 32));
}

mlir::MemRefType containerFlagType(mlir::MLIRContext* ctx) {
  return mlir::MemRefType::get({1}, mlir::IntegerType::get(ctx, 1));
}

// !llvm.ptr is not a valid memref element type; store it as i64 (pointer-as-integer).
mlir::MemRefType containerDataType(mlir::Type element_type) {
  if (mlir::isa<mlir::LLVM::LLVMPointerType>(element_type))
    element_type = mlir::IntegerType::get(element_type.getContext(), 64);
  return mlir::MemRefType::get({1}, element_type);
}

// getContainer() / getSyncPoint() already return StringRef (tablegen convenience accessor).
llvm::StringRef containerSymOf(mlir::Value val) {
  if (auto op = val.getDefiningOp<mlir::qsrir::GetContainerOp>())
    return op.getContainer();
  return {};
}

llvm::StringRef syncSymOf(mlir::Value val) {
  if (auto op = val.getDefiningOp<mlir::qsrir::GetSyncPointOp>())
    return op.getSyncPoint();
  return {};
}

#endif // RFLOW_MLIR_UTILITY_HPP
