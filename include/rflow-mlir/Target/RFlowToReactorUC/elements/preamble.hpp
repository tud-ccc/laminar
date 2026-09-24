#ifndef RFLOW_MLIR_PREAMBLE_HPP
#define RFLOW_MLIR_PREAMBLE_HPP

#include "../element_interface.hpp"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Target/RFlowToReactorUC/rflow_context.hpp"

#include <memory>

class CodeGenPreamble : public CodeGenElementInterface {
private:
  mlir::rflow::PreambleOp preamble_op_;
  std::shared_ptr<RFlowContext> rflow_context_;
  std::filesystem::path base_path_;

public:
  CodeGenPreamble(mlir::rflow::PreambleOp preamble_op, const std::shared_ptr<RFlowContext>& rflow_context,
                  const std::filesystem::path& base_path)
      : preamble_op_(preamble_op)
      , rflow_context_(rflow_context)
      , base_path_(base_path) {};

  auto generate_struct(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_constructor(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_instantiation(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_initialization(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate() -> mlir::LogicalResult;
};

#endif // RFLOW_MLIR_PREAMBLE_HPP
