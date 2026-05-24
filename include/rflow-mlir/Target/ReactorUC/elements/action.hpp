//
// Created by tanneberger on 5/4/26.
//

#ifndef RFLOW_MLIR_ACTION_HPP
#define RFLOW_MLIR_ACTION_HPP

#include <rflow-mlir/Dialect/RFlow/IR/RFlowOps.h>
#include "../element_interface.hpp"
#include "action.hpp"

class CodeGenAction : public CodeGenElementInterface  {
private:
    mlir::rflow::ActionOp action_op_;

    auto number_sources(llvm::raw_ostream& stream) -> std::size_t;
    auto number_effects(llvm::raw_ostream& stream) -> std::size_t;
public:
    CodeGenAction(mlir::rflow::ActionOp action_op) : action_op_(action_op) {};

    auto generate_struct(llvm::raw_ostream& stream) -> code_gen_status final;
    auto generate_constructor(llvm::raw_ostream& stream) -> code_gen_status final;
    auto generate_instantiation(llvm::raw_ostream& stream) -> code_gen_status final;
    auto generate_initialization(llvm::raw_ostream& stream) -> code_gen_status final;
};


#endif // RFLOW_MLIR_ACTION_HPP
