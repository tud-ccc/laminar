//
// Created by tanneberger on 5/4/26.
//

#include "rflow-mlir/Target/ReactorUC/elements/output.hpp"

#include <format>

auto CodeGenOutput::generate_struct(llvm::raw_ostream &stream)
    -> code_gen_status
{
    stream << std::format(
        "LF_DEFINE_OUTPUT_STRUCT({}, {}, {}, {})\n",
        reactor_name_,
        output_name_,
        sources_size_,
        data_type_);
    return SUCCESS;
}

auto CodeGenOutput::generate_constructor(llvm::raw_ostream &stream)
    -> code_gen_status
{
    stream << std::format(
        "LF_DEFINE_OUTPUT_CTOR({}, {}, {})\n",
        reactor_name_,
        output_name_,
        sources_size_);
    return SUCCESS;
}

auto CodeGenOutput::generate_instantiation(llvm::raw_ostream &stream)
    -> code_gen_status
{
    stream << std::format(
        "LF_PORT_INSTANCE({}, {})\n",
        reactor_name_,
        output_name_,
        port_width_);
    return SUCCESS;
}

auto CodeGenOutput::generate_initialization(llvm::raw_ostream &stream)
    -> code_gen_status
{
    stream << std::format(
        "LF_INITIALIZE_PORT({}, {}, {})\n",
        reactor_name_,
        output_name_,
        port_width_);
    return SUCCESS;
}
