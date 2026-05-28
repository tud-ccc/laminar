//
// Created by tanneberger on 5/27/26.
//

#ifndef RFLOW_MLIR_FEDERATE_HPP
#define RFLOW_MLIR_FEDERATE_HPP

#include "reactor.hpp"

#include <filesystem>

class CodeGenFederate {
private:
    mlir::rflow::ReactorOp reactor_op_;
    mlir::ModuleOp module_op_;
    std::filesystem::path base_path_;

public:
    CodeGenFederate(
        mlir::rflow::ReactorOp reactor_op,
        mlir::ModuleOp module_op,
        std::filesystem::path base_path)
            : reactor_op_(reactor_op),
              module_op_(module_op),
              base_path_(std::move(base_path)) {

              };

    auto generate() -> code_gen_status;
};

#endif // RFLOW_MLIR_FEDERATE_HPP
