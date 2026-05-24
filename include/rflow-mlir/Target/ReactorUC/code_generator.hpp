#ifndef RFLOW_MLIR_CODE_GENERATOR_HPP
#define RFLOW_MLIR_CODE_GENERATOR_HPP

#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include <filesystem>

class DeploymentGenerator {
private:
    mlir::rflow::DeploymentOp deployment_op_;

    /// Analyze the deployment and extract federate information
    void analyze_deployment();

    /// Generate code for a single federate
    void generate_federate(const std::filesystem::path& output_dir) const;

public:
    explicit DeploymentGenerator(
        const mlir::rflow::DeploymentOp& deployment_op);
    ~DeploymentGenerator();

    /// Generate all code for the deployment
    void generate() const;

    /// Generate code to a specific output directory
    void generate_to(const std::filesystem::path& output_dir) const;
};


#endif // RFLOW_MLIR_CODE_GENERATOR_HPP
