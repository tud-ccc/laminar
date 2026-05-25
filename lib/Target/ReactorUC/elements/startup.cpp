//
// Created by tanneberger on 5/4/26.
//

#include "rflow-mlir/Target/ReactorUC/elements/startup.hpp"

#include "rflow-code-gen/elements/federate_instance.hpp"

#include <format>
#include <iostream>

auto CodeGenStartup::generate_struct(llvm::raw_ostream &stream)
    -> code_gen_status
{
    stream << std::format(
        "LF_DEFINE_STARTUP_STRUCT({}, {}, {})\n",
        reactor_name_,
        effect_size_,
        observers_size_);
    return SUCCESS;
}

auto CodeGenStartup::generate_constructor(llvm::raw_ostream &stream)
    -> code_gen_status
{

    stream << std::format("LF_DEFINE_STARTUP_CTOR({});", reactor_name_);
    return SUCCESS;
}

auto CodeGenStartup::generate_instantiation(llvm::raw_ostream &stream)
    -> code_gen_status
{
    stream << std::format("LF_STARTUP_INSTANCE({})\n", reactor_name_);
    return SUCCESS;
}

auto CodeGenStartup::generate_initialization(llvm::raw_ostream &stream)
    -> code_gen_status
{
    stream << std::format("LF_INITIALIZE_STARTUP({})\n", reactor_name_);
    return SUCCESS;
}
