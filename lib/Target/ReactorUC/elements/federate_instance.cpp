//
// Created by tanneberger on 5/7/26.
//

#include "rflow-mlir/Target/ReactorUC/elements/federate_instance.hpp"

#include <format>

CodeGenFederateInstance::CodeGenFederateInstance(
    const std::string &parent_name,
    const std::string &reactor_type,
    const std::string &instance_name,
    int bank_width)
        : parent_name_(parent_name),
          reactor_type_(reactor_type),
          instance_name_(instance_name),
          bank_width_(bank_width)
{}

auto CodeGenFederateInstance::generate_struct(llvm::raw_ostream &stream)
    -> code_gen_status
{
    stream << std::format(
        "LF_CHILD_REACTOR_INSTANCE(Reactor_{}, {}, {});\n",
        reactor_type_,
        instance_name_,
        bank_width_);
    return SUCCESS;
}

auto CodeGenFederateInstance::generate_constructor(llvm::raw_ostream &stream)
    -> code_gen_status
{
    // Child reactor constructors are defined in the reactor's own source file
    stream << "";
    return SUCCESS;
}

auto CodeGenFederateInstance::generate_instantiation(llvm::raw_ostream &stream)
    -> code_gen_status
{
    stream << std::format(
        "LF_CHILD_REACTOR_INSTANCE(Reactor_{}, {}, {});\n",
        reactor_type_,
        instance_name_,
        bank_width_);
    return SUCCESS;
}

auto CodeGenFederateInstance::generate_initialization(llvm::raw_ostream &stream)
    -> code_gen_status
{
    stream << std::format(
        "LF_INITIALIZE_CHILD_REACTOR(Reactor_{}, {}, {});\n",
        reactor_type_,
        instance_name_,
        bank_width_);
    return SUCCESS;
}