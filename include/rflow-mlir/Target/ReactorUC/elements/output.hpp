//
// Created by tanneberger on 5/4/26.
//

#ifndef RFLOW_MLIR_OUTPUT_HPP
#define RFLOW_MLIR_OUTPUT_HPP

#include "../element_interface.hpp"
#include "../util/c_conversion.hpp"
#include "rflow-code-gen/elements/federate_instance.hpp"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Target/ReactorUC/rflow_context.hpp"

#include <iostream>
#include <memory>

class CodeGenOutput : public CodeGenElementInterface {
private:
    mlir::rflow::OutputOp output_op_;
    std::shared_ptr<RFlowContext> rflow_context_;
    std::string reactor_name_;
    std::string output_name_;
    std::size_t sources_size_;
    std::string data_type_;
    std::size_t port_width_;

public:
    CodeGenOutput(
        mlir::rflow::OutputOp output_op,
        const std::shared_ptr<RFlowContext> &rflow_context)
            : output_op_(output_op),
              rflow_context_(rflow_context)
    {
        mlir::rflow::ReactorOp parent_reactor =
            output_op_->getParentOfType<mlir::rflow::ReactorOp>();
        reactor_name_ = parent_reactor.getName().str();
        output_name_ = "TODO"; // TODO: currently strange IR syntax
        sources_size_ = mlir::rflow::analysis::countOutputSources(
            output_op_.getValue(),
            parent_reactor);
        data_type_ = to_c_type(output_op_.getValue().getType());
        port_width_ = 1; // TODO:
    };

    auto generate_struct(llvm::raw_ostream &stream) -> code_gen_status final;
    auto generate_constructor(llvm::raw_ostream &stream)
        -> code_gen_status final;
    auto generate_instantiation(llvm::raw_ostream &stream)
        -> code_gen_status final;
    auto generate_initialization(llvm::raw_ostream &stream)
        -> code_gen_status final;
};

#endif // RFLOW_MLIR_OUTPUT_HPP
