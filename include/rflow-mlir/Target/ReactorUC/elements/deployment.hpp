//
// Created by tanneberger on 5/4/26.
//

#ifndef RFLOW_MLIR_DEPLOYMENT_HPP
#define RFLOW_MLIR_DEPLOYMENT_HPP

#include "rflow-mlir/Target/ReactorUC/util/time.hpp"
#include "rflow-mlir/Target/ReactorUC/rflow_context.hpp"

#include <rflow-mlir/Dialect/RFlow/IR/RFlowOps.h>

#include <filesystem>
#include <utility>

class CodeGenDeployment {
private:
  mlir::rflow::DeploymentOp deployment_op_;
  std::shared_ptr<RFlowContext> rflow_context_;
  std::string deployment_name_;
  std::filesystem::path base_path_;
  std::vector<mlir::rflow::InstanceOp> instance_ops_;
  std::vector<mlir::rflow::ConnectOp> connect_ops_;

public:
  CodeGenDeployment(mlir::rflow::DeploymentOp deployment_op, const std::shared_ptr<RFlowContext>& rflow_context,
                    std::filesystem::path base_path)
      : deployment_op_(deployment_op)
      , rflow_context_(rflow_context)
      , base_path_(std::move(base_path)) {

    deployment_name_ = mlir::dyn_cast<mlir::NameLoc>(deployment_op_.getLoc()).getName().str();

    for (auto& region : deployment_op_->getRegions()) {
      for (auto& block : region.getBlocks()) {
        for (auto& op : block.getOperations()) {
          if (auto instance_op = llvm::dyn_cast<mlir::rflow::InstanceOp>(&op)) {
            instance_ops_.push_back(instance_op);
          }
          if (auto connectOp = llvm::dyn_cast<mlir::rflow::ConnectOp>(&op)) {
            connect_ops_.push_back(connectOp);
          }
        }
      }
    }
  };

  auto is_federated() const -> bool { return instance_ops_.size() > 1; }
  auto generate() -> mlir::LogicalResult;
};

#endif // RFLOW_MLIR_DEPLOYMENT_HPP
