//
// Created by tanneberger on 5/4/26.
//

#ifndef RFLOW_MLIR_REACTION_HPP
#define RFLOW_MLIR_REACTION_HPP

#include "../element_interface.hpp"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-code-gen/elements/federate_instance.hpp"

#include <iostream>

class CodeGenReaction : public CodeGenElementInterface  {
private:
    mlir::rflow::ReactionOp reaction_op_;
    std::string reactor_name_;
    std::string reaction_name_;
    std::size_t effect_size_;

public:
    CodeGenReaction(mlir::rflow::ReactionOp reaction_op) : reaction_op_(reaction_op) {
        auto parent_reactor = reaction_op_.getParentOp<mlir::rflow::ReactorOp>();
        reactor_name_ = parent_reactor.getName().str();
        reaction_name_ = reaction_op_.getName().str();
        effect_size_ = mlir::rflow::analysis::countEffects(reaction_op_);
    };

    auto generate_struct(llvm::raw_ostream& stream) -> code_gen_status final;
    auto generate_constructor(llvm::raw_ostream& stream) -> code_gen_status final;
    auto generate_instantiation(llvm::raw_ostream& stream) -> code_gen_status final;
    auto generate_initialization(llvm::raw_ostream& stream) -> code_gen_status final;
};


#endif // RFLOW_MLIR_REACTION_HPP
