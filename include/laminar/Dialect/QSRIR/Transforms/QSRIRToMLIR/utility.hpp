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

// Emit a call to one of the three C-level sync debug hooks declared in runtime.c:
//   void __rflow_debug_signal(const char*)
//   void __rflow_debug_await_enter(const char*)
//   void __rflow_debug_await_exit(const char*)
//
// The helpers create a private LLVM global string constant for `sp_name` (one
// per unique name) and emit an llvm.call to `fn_name`.  Both the global and the
// function declaration are created in the module-level body the first time they
// are needed; subsequent calls reuse the existing symbols.
inline void emit_debug_sync_call(mlir::PatternRewriter& rewriter, mlir::Location loc, mlir::ModuleOp module_op,
                                 llvm::StringRef fn_name, llvm::StringRef sp_name) {
  auto* ctx = rewriter.getContext();
  auto ptr_ty = mlir::LLVM::LLVMPointerType::get(ctx);
  auto void_ty = mlir::LLVM::LLVMVoidType::get(ctx);
  auto fn_ty = mlir::LLVM::LLVMFunctionType::get(void_ty, {ptr_ty});

  // Ensure the external C function is declared once.
  if (!module_op.lookupSymbol(fn_name)) {
    mlir::OpBuilder::InsertionGuard g(rewriter);
    rewriter.setInsertionPointToStart(module_op.getBody());
    auto fn_decl = mlir::LLVM::LLVMFuncOp::create(rewriter, loc, fn_name, fn_ty);
    fn_decl.setLinkage(mlir::LLVM::Linkage::External);
  }

  // Create a unique global constant string for this sync point name (with NUL).
  std::string global_name = ("__rflow_sp_str_" + sp_name).str();
  // Build the NUL-terminated string explicitly — Twine/StringRef do not preserve
  // embedded NUL bytes, so we append '\0' to a std::string directly.
  std::string str_with_nul = sp_name.str();
  str_with_nul += '\0';
  const unsigned str_len = static_cast<unsigned>(str_with_nul.size());
  if (!module_op.lookupSymbol(global_name)) {
    mlir::OpBuilder::InsertionGuard g(rewriter);
    rewriter.setInsertionPointToStart(module_op.getBody());
    auto str_attr = rewriter.getStringAttr(llvm::StringRef(str_with_nul.data(), str_len));
    auto arr_ty = mlir::LLVM::LLVMArrayType::get(mlir::IntegerType::get(ctx, 8), str_len);
    auto global =
        mlir::LLVM::GlobalOp::create(rewriter, loc, arr_ty,
                                     /*isConstant=*/true, mlir::LLVM::Linkage::Private, global_name, str_attr);
    global.setUnnamedAddr(mlir::LLVM::UnnamedAddr::Global);
  }

  // GEP to get i8* pointing at the first character.
  auto i8_ty = mlir::IntegerType::get(ctx, 8);
  auto i64_ty = mlir::IntegerType::get(ctx, 64);
  auto arr_ty = mlir::LLVM::LLVMArrayType::get(i8_ty, str_len);
  auto addr = mlir::LLVM::AddressOfOp::create(rewriter, loc, ptr_ty, global_name);
  auto zero64 = mlir::LLVM::ConstantOp::create(rewriter, loc, i64_ty, (int64_t)0);
  auto gep =
      mlir::LLVM::GEPOp::create(rewriter, loc, ptr_ty, arr_ty, addr.getResult(), mlir::ValueRange{zero64, zero64});

  mlir::LLVM::CallOp::create(rewriter, loc, mlir::TypeRange{}, fn_name, mlir::ValueRange{gep.getResult()});
}

#endif // QSRIR_TO_MLIR_UTILITY_HPP
