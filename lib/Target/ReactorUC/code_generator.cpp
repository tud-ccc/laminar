//
// Created by tanneberger on 5/3/26.
//

#include "rflow-mlir/Target/ReactorUC/code_generator.hpp"

#include "rflow-mlir/Target/ReactorUC/elements/federate.hpp"

#include <fstream>
#include <iostream>
#include <set>

DeploymentGenerator::DeploymentGenerator(
    const mlir::rflow::DeploymentOp &deployment_op)
        : deployment_op_(deployment_op)
{
    analyze_deployment();
}

DeploymentGenerator::~DeploymentGenerator() = default;

void DeploymentGenerator::analyze_deployment()
{
    // Collect all instances
    std::map<std::string, std::string>
        instances; // instance name -> reactor type

    for (auto &op : deployment_op_.getBody().getOps()) {
        if (auto instance = mlir::dyn_cast<mlir::rflow::InstanceOp>(op)) {
            instances[instance.getSymName().str()] =
                instance.getReactorType().str();
        }
    }
}

void DeploymentGenerator::generate() const
{
    // Generate to current directory by default
    generate_to(std::filesystem::current_path());
}

void DeploymentGenerator::generate_to(
    const std::filesystem::path &output_dir) const
{}

void DeploymentGenerator::generate_federate(
    const std::filesystem::path &output_dir) const
{}
