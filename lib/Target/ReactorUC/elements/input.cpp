//
// Created by tanneberger on 5/4/26.
//

#include "rflow-mlir/Target/ReactorUC/elements/input.hpp"

#include <format>

auto CodeGenInput::generate_struct(llvm::raw_ostream &stream) -> code_gen_status
{
    stream << std::format(
        "LF_DEFINE_INPUT_STRUCT({}, {}, {}, {}, {}, {})\n",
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
    stream << std::format(
        "LF_DEFINE_INPUT_CTOR({}, {}, {}, {}, {}, {})\n",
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
    stream << std::format(
        "LF_PORT_INSTANCE({}, {})\n",
        reactor_name_,
        input_name_,
        port_width_);
    return SUCCESS;
}

auto CodeGenInput::generate_initialization(llvm::raw_ostream &stream)
    -> code_gen_status
{
    stream << std::format(
        "LF_INITIALIZE_PORT({}, {}, {})\n",
        reactor_name_,
        input_name_,
        port_width_);
    return SUCCESS;
}
