//
// Created by tanneberger on 5/4/26.
//

#include "rflow-mlir/Target/ReactorUC/elements/state.hpp"

#include "llvm/Support/FormatVariadic.h"

auto CodeGenState::generate_struct(llvm::raw_ostream &stream) -> code_gen_status
{
    return SUCCESS;
}

auto CodeGenState::generate_constructor(llvm::raw_ostream &stream)
    -> code_gen_status
{
    return SUCCESS;
}

auto CodeGenState::generate_instantiation(llvm::raw_ostream &stream)
    -> code_gen_status
{
    stream << llvm::formatv("{0} {1};\n", data_type_, state_name_);
    return SUCCESS;
}

auto CodeGenState::generate_initialization(llvm::raw_ostream &stream)
    -> code_gen_status
{
    if (initial_value_.has_value()) {

        stream << llvm::formatv(
            "this->{0} = {1}\n",
            state_name_,
            initial_value_.value());
    }
    return SUCCESS;
}
