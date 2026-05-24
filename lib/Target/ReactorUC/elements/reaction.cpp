//
// Created by tanneberger on 5/4/26.
//


#include "rflow-mlir/Target/ReactorUC/elements/reaction.hpp"

auto CodeGenReaction::generate_struct(llvm::raw_ostream& stream) -> code_gen_status {
    stream << "LF_TIMER_GENERATE_STRUCT";
    return SUCCESS;
}

auto CodeGenReaction::generate_constructor(llvm::raw_ostream& stream) -> code_gen_status {
    stream << "LF_TIMER_GENERATE_CTOR";
    return SUCCESS;
}

auto CodeGenReaction::generate_instantiation(llvm::raw_ostream& stream) -> code_gen_status {
    stream << "LF_TIMER_INSTANTIATION";
    return SUCCESS;
}

auto CodeGenReaction::generate_initialization(llvm::raw_ostream& stream) -> code_gen_status {
    stream << "LF_TIMER_INITIALIZATION";
    return SUCCESS;
}

