//
// Created by tanneberger on 5/4/26.
//

#include "rflow-mlir/Target/ReactorUC/elements/input.hpp"

#include "llvm/Support/FormatVariadic.h"

auto CodeGenInput::generate_struct(llvm::raw_ostream &stream) -> code_gen_status
{
    stream << llvm::formatv(
        "LF_DEFINE_INPUT_STRUCT({0}, {1}, {2}, {3}, {4}, {5})\n",
        reactor_name_,
        input_name_,
        effect_size_,
        observers_size_,
        data_type_,
        num_conns_out_);
    return SUCCESS;
}

auto CodeGenInput::generate_constructor(llvm::raw_ostream &stream)
    -> code_gen_status
{
    stream << llvm::formatv(
        "LF_DEFINE_INPUT_CTOR({0}, {1}, {2}, {3}, {4}, {5})\n",
        reactor_name_,
        input_name_,
        effect_size_,
        observers_size_,
        data_type_,
        num_conns_out_);
    return SUCCESS;
}

auto CodeGenInput::generate_instantiation(llvm::raw_ostream &stream)
    -> code_gen_status
{
    stream << llvm::formatv(
        "LF_PORT_INSTANCE({0}, {1}, {2})\n",
        reactor_name_,
        input_name_,
        port_width_);
    return SUCCESS;
}

auto CodeGenInput::generate_initialization(llvm::raw_ostream &stream)
    -> code_gen_status
{
    stream << llvm::formatv(
        "LF_INITIALIZE_PORT({0}, {1}, {2})\n",
        reactor_name_,
        input_name_,
        port_width_);
    return SUCCESS;
}
