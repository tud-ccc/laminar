#ifndef RFLOW_MLIR_ELEMENT_INTERFACE_HPP
#define RFLOW_MLIR_ELEMENT_INTERFACE_HPP

#include "mlir/Support/LogicalResult.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowTypes.h"

#define RETURN_IF_FAILED(expr)                                                                                         \
  if (mlir::failed(expr))                                                                                              \
  return mlir::failure()

class CodeGenElementInterface {
public:
  virtual ~CodeGenElementInterface() = default;
  virtual auto generate_struct(llvm::raw_ostream& stream) -> mlir::LogicalResult = 0;
  virtual auto generate_constructor(llvm::raw_ostream& stream) -> mlir::LogicalResult = 0;
  virtual auto generate_instantiation(llvm::raw_ostream& stream) -> mlir::LogicalResult = 0;
  virtual auto generate_initialization(llvm::raw_ostream& stream) -> mlir::LogicalResult = 0;
};

#endif // RFLOW_MLIR_ELEMENT_INTERFACE_HPP
