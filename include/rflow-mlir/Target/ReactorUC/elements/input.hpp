//
// Created by tanneberger on 5/4/26.
//

#ifndef RFLOW_MLIR_INPUT_HPP
#define RFLOW_MLIR_INPUT_HPP

#include "../element_interface.hpp"
#include "../util/c_conversion.hpp"
#include "rflow-analysis/elements/federate_instance.hpp"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Target/ReactorUC/rflow_context.hpp"

#include <iostream>
#include <memory>

class CodeGenInput : public CodeGenElementInterface {
private:
    mlir::rflow::InputOp input_op_;
    std::shared_ptr<RFlowContext> rflow_context_;
    std::string reactor_name_;
    std::string input_name_;
    std::size_t effect_size_;
    std::size_t observers_size_;
    std::string data_type_;
    std::size_t num_conns_out_;
    std::size_t port_width_;

public:
    CodeGenInput(
        mlir::rflow::InputOp input_op,
        const std::shared_ptr<RFlowContext> &rflow_context)
            : input_op_(input_op),
              rflow_context_(rflow_context)
    {
        mlir::rflow::ReactorOp parent_reactor =
            input_op_->getParentOfType<mlir::rflow::ReactorOp>();
        reactor_name_ = parent_reactor.getName().str();
        input_name_ = input_op_->getName().getStringRef().str();
        effect_size_ =
            mlir::rflow::analysis::countInputEffects(input_op_, parent_reactor);
        observers_size_ = 0; // TODO:
        data_type_ = to_c_type(input_op_.getValue().getType());
        num_conns_out_ = 0; // TODO:
        port_width_ = 1;    // TODO:
    };

    auto generate_struct(llvm::raw_ostream &stream) -> code_gen_status final;
    auto generate_constructor(llvm::raw_ostream &stream)
        -> code_gen_status final;
    auto generate_instantiation(llvm::raw_ostream &stream)
        -> code_gen_status final;
    auto generate_initialization(llvm::raw_ostream &stream)
        -> code_gen_status final;
};

#endif // RFLOW_MLIR_INPUT_HPP
