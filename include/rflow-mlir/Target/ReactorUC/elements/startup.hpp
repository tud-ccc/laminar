//
// Created by tanneberger on 5/4/26.
//

#ifndef RFLOW_MLIR_STARTUP_HPP
#define RFLOW_MLIR_STARTUP_HPP

#include "../element_interface.hpp"
#include "../util/time.hpp"
#include "rflow-code-gen/elements/federate_instance.hpp"
#include "rflow-mlir/Target/ReactorUC/rflow_context.hpp"

#include <memory>
#include <rflow-mlir/Dialect/RFlow/IR/RFlowOps.h>

class CodeGenStartup : public CodeGenElementInterface {
private:
    mlir::rflow::ActionOp startup_op_;
    std::shared_ptr<RFlowContext> rflow_context_;
    std::string reactor_name_;
    std::size_t effect_size_;
    std::size_t observers_size_;

public:
    CodeGenStartup(
        mlir::rflow::StartupOp startup_op,
        const std::shared_ptr<RFlowContext> &rflow_context)
            : startup_op_(startup_op),
              rflow_context_(rflow_context)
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
