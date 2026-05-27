//
// Created by tanneberger on 5/7/26.
//

#include "rflow-mlir/Target/ReactorUC/elements/instance.hpp"

#include <format>

auto CodeGenInstance::generate_struct(llvm::raw_ostream &stream)
    -> code_gen_status
{
    stream << std::format(
        "LF_CHILD_REACTOR_INSTANCE(Reactor_{}, {}, {});\n",
        reactor_type_,
        instance_name_,
        bank_width_);
    return SUCCESS;
}

auto CodeGenInstance::generate_constructor(llvm::raw_ostream &stream)
    -> code_gen_status
{
    // Instance reactor constructors are defined in the reactor's own source
    // file
    stream << "";
    return SUCCESS;
}

auto CodeGenInstance::generate_instantiation(llvm::raw_ostream &stream)
    -> code_gen_status
{
    stream << std::format(
        "LF_CHILD_REACTOR_INSTANCE(Reactor_{}, {}, {});\n",
        reactor_type_,
        instance_name_,
        bank_width_);
    return SUCCESS;
}

auto CodeGenInstance::generate_initialization(llvm::raw_ostream &stream)
    -> code_gen_status
{
    stream << std::format(
        "LF_INITIALIZE_CHILD_REACTOR(Reactor_{}, {}, {});\n",
        reactor_type_,
        instance_name_,
        bank_width_);
    return SUCCESS;
}