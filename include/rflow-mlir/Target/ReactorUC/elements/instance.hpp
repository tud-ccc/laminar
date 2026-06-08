//
// Created by tanneberger on 5/7/26.
//

#ifndef RFLOW_MLIR_INSTANCE_HPP
#define RFLOW_MLIR_INSTANCE_HPP

#include "../element_interface.hpp"
#include "rflow-mlir/Target/ReactorUC/rflow_context.hpp"
#include "rflow-analysis/elements/reactor.hpp"

#include <memory>
#include <string>

class CodeGenInstance : public CodeGenElementInterface {
  mlir::rflow::InstanceOp instance_op_;
  std::shared_ptr<RFlowContext> rflow_context_;

  std::string instance_name_;
  std::string reactor_type_;
  std::filesystem::path base_path_;
  std::size_t bank_width_ = 0;

public:
  CodeGenInstance(mlir::rflow::InstanceOp instance_op, const std::shared_ptr<RFlowContext>& rflow_context,
                  const std::filesystem::path& base_path)
      : instance_op_(instance_op)
      , rflow_context_(rflow_context)
      , base_path_(base_path) {
    instance_name_ = instance_op_.getSymName();
    reactor_type_ = instance_op_.getReactorType();
    bank_width_ = 1;
  };

  auto generate_struct(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_constructor(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_instantiation(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_initialization(llvm::raw_ostream& stream) -> mlir::LogicalResult final;

  auto create_folder() -> mlir::LogicalResult;
  auto needs_folders() noexcept -> bool;
  auto generate_include(llvm::raw_ostream& stream) -> mlir::LogicalResult;
  auto generate_child() -> mlir::LogicalResult;
};

#endif // RFLOW_MLIR_INSTANCE_HPP
