//
// Created by tanneberger on 6/8/26.
//

#ifndef RFLOW_MLIR_ENTRY_POINT_HPP
#define RFLOW_MLIR_ENTRY_POINT_HPP
#include "rflow-mlir/Target/RFlowToReactorUC/rflow_context.hpp"

class CodeGenEntryPoint {
private:
  mlir::rflow::InstanceOp instance_op_;
  std::shared_ptr<RFlowContext> rflow_context_;
  std::filesystem::path base_path_;

public:
  CodeGenEntryPoint(mlir::rflow::InstanceOp instance_op, const std::shared_ptr<RFlowContext>& rflow_context,
                    std::filesystem::path base_path)
      : instance_op_(instance_op)
      , rflow_context_(rflow_context)
      , base_path_(base_path) {}

  auto generate_lf_main() -> mlir::LogicalResult;
  auto generate_cmakelists() -> mlir::LogicalResult;
};

#endif // RFLOW_MLIR_ENTRY_POINT_HPP
