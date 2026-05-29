//
// Created by tanneberger on 5/4/26.
//

#ifndef RFLOW_MLIR_DEPLOYMENT_HPP
#define RFLOW_MLIR_DEPLOYMENT_HPP

#include "../element_interface.hpp"
#include "../util/time.hpp"
#include "rflow-code-gen/elements/federate_instance.hpp"
#include "rflow-mlir/Target/ReactorUC/rflow_context.hpp"

#include <filesystem>
#include <rflow-mlir/Dialect/RFlow/IR/RFlowOps.h>
#include <utility>

class CodeGenDeployment {
private:
    mlir::rflow::ActionOp deployment_op_;
    std::shared_ptr<RFlowContext> rflow_context_;
    std::string deployment_name_;
    std::filesystem::path base_path_;

public:
    CodeGenDeployment(
        mlir::rflow::DeploymentOp deployment_op,
        const std::shared_ptr<RFlowContext> &rflow_context,
        std::filesystem::path base_path)
            : deployment_op_(deployment_op),
              rflow_context_(rflow_context),
              base_path_(std::move(base_path))
    {
        deployment_name_ = deployment_op_.getName().str();
    };

    auto generate() -> code_gen_status;
};

#endif // RFLOW_MLIR_DEPLOYMENT_HPP
