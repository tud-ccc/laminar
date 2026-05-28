//
// Created by tanneberger on 5/4/26.
//

#ifndef RFLOW_MLIR_STARTUP_HPP
#define RFLOW_MLIR_STARTUP_HPP

#include "../element_interface.hpp"
#include "../util/time.hpp"
#include "rflow-code-gen/elements/federate_instance.hpp"

#include <rflow-mlir/Dialect/RFlow/IR/RFlowOps.h>

class CodeGenStartup : public CodeGenElementInterface {
private:
    mlir::rflow::ActionOp startup_op_;
    mlir::ModuleOp module_op_;
    std::string reactor_name_;
    std::size_t effect_size_;
    std::size_t observers_size_;

public:
    CodeGenStartup(mlir::rflow::StartupOp startup_op, mlir::ModuleOp module_op)
            : startup_op_(startup_op),
              module_op_(module_op)
    {
        auto parent_reactor = startup_op_.getParentOp<mlir::rflow::ReactorOp>();
        reactor_name_ = parent_reactor.getName().str();
        effect_size_ = 0;    // TODO:
        observers_size_ = 0; // TODO:
    };

    auto generate_struct(llvm::raw_ostream &stream) -> code_gen_status final;
    auto generate_constructor(llvm::raw_ostream &stream)
        -> code_gen_status final;
    auto generate_instantiation(llvm::raw_ostream &stream)
        -> code_gen_status final;
    auto generate_initialization(llvm::raw_ostream &stream)
        -> code_gen_status final;
};

#endif // RFLOW_MLIR_STARTUP_HPP
