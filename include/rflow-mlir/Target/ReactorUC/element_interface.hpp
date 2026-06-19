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
  // Optional post-initialization phase for wiring dependencies (e.g. reaction trigger/effect registration).
  // Default is a no-op so only elements that produce dependency code need to override it.
  virtual auto generate_dependencies(llvm::raw_ostream& stream) -> mlir::LogicalResult {
    (void)stream;
    return mlir::success();
  }
};

#endif // RFLOW_MLIR_ELEMENT_INTERFACE_HPP
