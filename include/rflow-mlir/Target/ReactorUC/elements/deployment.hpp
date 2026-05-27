//
// Created by tanneberger on 5/4/26.
//

#ifndef RFLOW_MLIR_DEPLOYMENT_HPP
#define RFLOW_MLIR_DEPLOYMENT_HPP

#include "../element_interface.hpp"
#include "../util/time.hpp"
#include "rflow-code-gen/elements/federate_instance.hpp"

#include <rflow-mlir/Dialect/RFlow/IR/RFlowOps.h>

class CodeGenDeployment {
private:
    mlir::rflow::ActionOp deployment_op_;
    std::string deployment_name_;

public:
    CodeGenDeployment(mlir::rflow::DeploymentOp deployment_op)
            : deployment_op_(deployment_op) {
        deployment_name_ = deployment_op_.getName().str();
    };

    auto generate() -> code_gen_status;
};


#endif // RFLOW_MLIR_DEPLOYMENT_HPP
