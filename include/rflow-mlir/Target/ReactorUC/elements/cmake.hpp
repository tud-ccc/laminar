//
// Created by tanneberger on 5/4/26.
//

#ifndef RFLOW_MLIR_CMAKE_HPP
#define RFLOW_MLIR_CMAKE_HPP

#include "../element_interface.hpp"
#include "rflow-mlir/Target/ReactorUC/rflow_context.hpp"

#include <iostream>
#include <memory>

class CodeGenCMakefile {
private:
    std::shared_ptr<RFlowContext> rflow_context_;

public:
    CodeGenCMakefile(const std::shared_ptr<RFlowContext> &rflow_context)
            : rflow_context_(rflow_context) {};

    auto generate(const std::string &federate_name) -> code_gen_status;
};

#endif // RFLOW_MLIR_CMAKE_HPP
