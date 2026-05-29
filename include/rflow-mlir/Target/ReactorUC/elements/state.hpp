//
// Created by tanneberger on 5/4/26.
//

#ifndef RFLOW_MLIR_STATE_HPP
#define RFLOW_MLIR_STATE_HPP

#include "../element_interface.hpp"
#include "../util/c_conversion.hpp"
#include "rflow-analysis/elements/federate_instance.hpp"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Target/ReactorUC/rflow_context.hpp"

#include <iostream>
#include <memory>
#include <optional>

class CodeGenState : public CodeGenElementInterface {
private:
    mlir::rflow::StateOp state_op_;
    std::shared_ptr<RFlowContext> rflow_context_;

    std::string state_name_;
    std::string data_type_;
    std::optional<std::string> initial_value_;

public:
    CodeGenState(
        mlir::rflow::StateOp state_op,
        const std::shared_ptr<RFlowContext> &rflow_context)
            : state_op_(state_op),
              rflow_context_(rflow_context)
    {
        state_name_ = state_op_.getSymName().str();
        data_type_ = to_c_type(state_op_.getStateType());

        if (state_op_->hasAttr("initial_value")) {
            initial_value_ =
                state_op_->getAttrOfType<mlir::StringAttr>("initial_value")
                    .str();
        } else {
            initial_value_ = std::nullopt;
        }
    };

    auto generate_struct(llvm::raw_ostream &stream) -> code_gen_status final;
    auto generate_constructor(llvm::raw_ostream &stream)
        -> code_gen_status final;
    auto generate_instantiation(llvm::raw_ostream &stream)
        -> code_gen_status final;
    auto generate_initialization(llvm::raw_ostream &stream)
        -> code_gen_status final;
};

#endif // RFLOW_MLIR_STATE_HPP
