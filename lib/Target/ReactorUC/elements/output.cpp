//
// Created by tanneberger on 5/4/26.
//

#include "rflow-mlir/Target/ReactorUC/elements/output.hpp"

#include "llvm/Support/FormatVariadic.h"

auto CodeGenOutput::generate_struct(llvm::raw_ostream &stream)
    -> code_gen_status
{
    stream << llvm::formatv(
        "LF_DEFINE_OUTPUT_STRUCT({0}, {1}, {2}, {3})\n",
        reactor_name_,
        output_name_,
        sources_size_,
        data_type_);
    return SUCCESS;
}

auto CodeGenOutput::generate_constructor(llvm::raw_ostream &stream)
    -> code_gen_status
{
    stream << llvm::formatv(
        "LF_DEFINE_OUTPUT_CTOR({0}, {1}, {2})\n",
        reactor_name_,
        output_name_,
        sources_size_);
    return SUCCESS;
}

auto CodeGenOutput::generate_instantiation(llvm::raw_ostream &stream)
    -> code_gen_status
{
    stream << llvm::formatv(
        "LF_PORT_INSTANCE({0}, {1}, {2})\n",
        reactor_name_,
        output_name_,
        port_width_);
    return SUCCESS;
}

auto CodeGenOutput::generate_initialization(llvm::raw_ostream &stream)
    -> code_gen_status
{
    stream << llvm::formatv(
        "LF_INITIALIZE_PORT({0}, {1}, {2})\n",
        reactor_name_,
        output_name_,
        port_width_);
    return SUCCESS;
}
