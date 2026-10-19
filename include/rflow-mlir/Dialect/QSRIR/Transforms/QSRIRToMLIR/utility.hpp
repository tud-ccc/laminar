//
// Created by tanneberger on 8/24/26.
//

#ifndef QSRIR_TO_MLIR_UTILITY_HPP
#define QSRIR_TO_MLIR_UTILITY_HPP

#include "mlir/Dialect/Arith/IR/Arith.h"
#include "mlir/Dialect/Func/IR/FuncOps.h"
#include "mlir/Dialect/LLVMIR/LLVMDialect.h"

// returns the atomic memref type used by the lowered sync point
inline auto sync_point_counter_type(mlir::MLIRContext* ctx) -> mlir::MemRefType {
  return mlir::MemRefType::get({1}, mlir::IntegerType::get(ctx, 32));
}

// returns the type used by the flag of the lowered container
inline auto container_flag_type(mlir::MLIRContext* ctx) -> mlir::MemRefType {
  return mlir::MemRefType::get({1}, mlir::IntegerType::get(ctx, 1));
}

// !llvm.ptr is not a valid memref element type; store it as i64 (pointer-as-integer).
inline auto container_data_type(mlir::Type element_type) -> mlir::MemRefType {
  if (mlir::isa<mlir::LLVM::LLVMPointerType>(element_type))
    element_type = mlir::IntegerType::get(element_type.getContext(), 64);
  return mlir::MemRefType::get({1}, element_type);
}

#endif // QSRIR_TO_MLIR_UTILITY_HPP
