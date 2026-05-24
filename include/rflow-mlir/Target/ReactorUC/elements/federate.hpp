//
// Created by tanneberger on 5/7/26.
//

#ifndef RFLOW_MLIR_FEDERATE_HPP
#define RFLOW_MLIR_FEDERATE_HPP

#include "reactor.hpp"

#include <string>
#include <vector>

/// Generates code for a single federate (one side of a federated system)
class CodeGenFederate : public mlir::rflow::ReactorOp, public CodeGenElementInterface{
public:
    explicit CodeGenFederate(
        const std::string& federate_name,
        const CodeGenReactor& main_reactor
    );

    /// Generate lf_federate.h content
    auto generate_header() const -> std::string;

    /// Generate lf_federate.c content
    auto generate_source() const -> std::string;

    /// Generate lf_start.h content
    auto generate_start_header() const -> std::string;

    /// Generate lf_start.c content
    auto generate_start_source(int num_events, int num_system_events,
                               int num_reactions, bool keepalive) const -> std::string;

    /// Generate lf_main.c content
    auto generate_main() const -> std::string;

private:
    std::string federate_name_;
    CodeGenReactor main_reactor_;

    auto generate_federate_struct() const -> std::string;
    auto generate_federate_ctor() const -> std::string;
};

#endif // RFLOW_MLIR_FEDERATE_HPP
