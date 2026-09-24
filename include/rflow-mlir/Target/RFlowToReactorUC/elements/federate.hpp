//
// Created by tanneberger on 5/27/26.
//

#ifndef RFLOW_MLIR_FEDERATE_HPP
#define RFLOW_MLIR_FEDERATE_HPP

#include "rflow-mlir/Target/RFlowToReactorUC/rflow_context.hpp"

#include <filesystem>
#include <memory>

class CodeGenFederate {
private:
  mlir::rflow::InstanceOp instance_op_;
  mlir::rflow::ReactorOp reactor_op_;
  std::shared_ptr<RFlowContext> rflow_context_;
  std::filesystem::path base_path_;
  std::string federate_name_;

public:
  CodeGenFederate(mlir::rflow::InstanceOp instance_op, mlir::rflow::ReactorOp reactor_op,
                  const std::shared_ptr<RFlowContext>& rflow_context, std::filesystem::path base_path)
      : instance_op_(instance_op)
      , reactor_op_(reactor_op)
      , rflow_context_(rflow_context)
      , base_path_(std::move(base_path)) {
    federate_name_ = mlir::dyn_cast<mlir::NameLoc>(instance_op_.getLoc()).getName().str();
    // base_path_.append(federate_name_);
  };

  auto generate() -> mlir::LogicalResult;
  auto generate_lf_start_c() -> mlir::LogicalResult;
  auto generate_lf_start_h() -> mlir::LogicalResult;
};

#endif // RFLOW_MLIR_FEDERATE_HPP
