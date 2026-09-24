//
// Created by tanneberger on 5/25/26.
//

#ifndef RFLOW_MLIR_C_TYPES_HPP
#define RFLOW_MLIR_C_TYPES_HPP

#include <string>

static std::string to_c_type(mlir::Type type) {
  if (type.isInteger(1))
    return "bool";
  if (type.isInteger(8))
    return "int8_t";
  if (type.isInteger(16))
    return "int16_t";
  if (type.isInteger(32))
    return "int32_t";
  if (type.isInteger(64))
    return "int64_t";
  if (type.isF32())
    return "float";
  if (type.isF64())
    return "double";
  if (type.isIndex())
    return "size_t";
  if (auto inp = dyn_cast<mlir::rflow::InputType>(type))
    return to_c_type(inp.getElementType());
  if (auto out = dyn_cast<mlir::rflow::OutputType>(type))
    return to_c_type(out.getElementType());
  return "void";
}

static bool convertRFlowToEmitC(mlir::Region& region, mlir::OpBuilder& builder);
static auto convert_to_c(mlir::Region& sourceRegion, mlir::MLIRContext* ctx, llvm::raw_ostream& os)
    -> mlir::LogicalResult;

#endif // RFLOW_MLIR_C_TYPES_HPP
