//
// Created by tanneberger on 5/7/26.
//

#ifndef RFLOW_MLIR_INSTANCE_HPP
#define RFLOW_MLIR_INSTANCE_HPP

#include "../element_interface.hpp"
#include "laminar/Target/RFlowToReactorUC/rflow_context.hpp"
#include "laminar/Analysis/elements/connect.hpp"
#include "laminar/Analysis/elements/reactor.hpp"

#include <memory>
#include <string>

class CodeGenInstance : public CodeGenElementInterface {
  mlir::rflow::InstanceOp instance_op_;
  std::shared_ptr<RFlowContext> rflow_context_;

  std::string instance_name_;
  std::string reactor_type_;
  std::filesystem::path base_path_;
  std::size_t bank_width_ = 0;

  // Cached result of resolving the child reactor type via the module symbol table.
  // Null/invalid when the type cannot be resolved (error reported at that point).
  mlir::rflow::ReactorOp resolved_reactor_op_;

public:
  CodeGenInstance(mlir::rflow::InstanceOp instance_op, const std::shared_ptr<RFlowContext>& rflow_context,
                  const std::filesystem::path& base_path);

  auto generate_struct(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_constructor(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_instantiation(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_initialization(llvm::raw_ostream& stream) -> mlir::LogicalResult final;

  auto create_folder() -> mlir::LogicalResult;
  auto needs_folders() noexcept -> bool;
  auto generate_include(llvm::raw_ostream& stream) -> mlir::LogicalResult;
  auto generate_child() -> mlir::LogicalResult;
  auto get_bank_width() -> std::size_t { return bank_width_; }
};

#endif // RFLOW_MLIR_INSTANCE_HPP
