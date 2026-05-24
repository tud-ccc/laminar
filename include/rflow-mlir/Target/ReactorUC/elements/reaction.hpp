//
// Created by tanneberger on 5/4/26.
//

#ifndef RFLOW_MLIR_REACTION_HPP
#define RFLOW_MLIR_REACTION_HPP

#include "../element_interface.hpp"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"

class CodeGenReaction : public CodeGenElementInterface  {
private:
    mlir::rflow::ReactionOp reaction_op_;
public:
    CodeGenReaction(mlir::rflow::ReactionOp reaction_op) : reaction_op_(reaction_op) {};

    auto generate_struct(llvm::raw_ostream& stream) -> code_gen_status final;
    auto generate_constructor(llvm::raw_ostream& stream) -> code_gen_status final;
    auto generate_instantiation(llvm::raw_ostream& stream) -> code_gen_status final;
    auto generate_initialization(llvm::raw_ostream& stream) -> code_gen_status final;
};


#endif // RFLOW_MLIR_REACTION_HPP
