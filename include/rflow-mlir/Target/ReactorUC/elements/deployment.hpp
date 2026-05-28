//
// Created by tanneberger on 5/4/26.
//

#ifndef RFLOW_MLIR_DEPLOYMENT_HPP
#define RFLOW_MLIR_DEPLOYMENT_HPP

#include "../element_interface.hpp"
#include "../util/time.hpp"
#include "rflow-code-gen/elements/federate_instance.hpp"

#include <filesystem>
#include <rflow-mlir/Dialect/RFlow/IR/RFlowOps.h>
#include <utility>

class CodeGenDeployment {
private:
    mlir::rflow::ActionOp deployment_op_;
    mlir::ModuleOp module_op_;
    std::string deployment_name_;
    std::filesystem::path base_path_;

public:
    CodeGenDeployment(
        mlir::rflow::DeploymentOp deployment_op,
        mlir::ModuleOp module_op,
        std::filesystem::path base_path)
            : deployment_op_(deployment_op),
              module_op_(module_op),
              base_path_(std::move(base_path))
    {
        deployment_name_ = deployment_op_.getName().str();
    };

    auto generate() -> code_gen_status;
};

#endif // RFLOW_MLIR_DEPLOYMENT_HPP
