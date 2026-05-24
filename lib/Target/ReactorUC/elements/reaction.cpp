//
// Created by tanneberger on 5/4/26.
//


#include "rflow-mlir/Target/ReactorUC/elements/reaction.hpp"

#include <format>

auto CodeGenReaction::generate_struct(llvm::raw_ostream& stream) -> code_gen_status {
    stream << std::format("LF_DEFINE_REACTION_STRUCT({}, {}, {})\n", reactor_name_, reaction_name_, effect_size_);
    return SUCCESS;
}

auto CodeGenReaction::generate_constructor(llvm::raw_ostream& stream) -> code_gen_status {
    stream << std::format("LF_DEFINE_REACTION_CTOR({}, {}, 0, NULL, NULL)\n", reactor_name_, reaction_name_);
    return SUCCESS;
}

auto CodeGenReaction::generate_instantiation(llvm::raw_ostream& stream) -> code_gen_status {
    stream << std::format("LF_INITIALIZE_REACTION({}, {}, NEVER)\n", reactor_name_, reaction_name_);
    return SUCCESS;
}

auto CodeGenReaction::generate_initialization(llvm::raw_ostream& stream) -> code_gen_status {
    stream << std::format("LF_REACTION_INSTANCE({}, {})\n", reactor_name_, reaction_name_);
    return SUCCESS;
}

