//
// Created by tanneberger on 5/4/26.
//

#include "rflow-mlir/Target/ReactorUC/elements/startup.hpp"

#include "rflow-code-gen/elements/federate_instance.hpp"

#include "llvm/Support/FormatVariadic.h"

#include <iostream>

auto CodeGenStartup::generate_struct(llvm::raw_ostream &stream)
    -> code_gen_status
{
    stream << llvm::formatv(
        "LF_DEFINE_STARTUP_STRUCT({0}, {1}, {2})\n",
        reactor_name_,
        effect_size_,
        observers_size_);
    return SUCCESS;
}

auto CodeGenStartup::generate_constructor(llvm::raw_ostream &stream)
    -> code_gen_status
{

    stream << llvm::formatv("LF_DEFINE_STARTUP_CTOR({0});", reactor_name_);
    return SUCCESS;
}

auto CodeGenStartup::generate_instantiation(llvm::raw_ostream &stream)
    -> code_gen_status
{
    stream << llvm::formatv("LF_STARTUP_INSTANCE({0})\n", reactor_name_);
    return SUCCESS;
}

auto CodeGenStartup::generate_initialization(llvm::raw_ostream &stream)
    -> code_gen_status
{
    stream << llvm::formatv("LF_INITIALIZE_STARTUP({0})\n", reactor_name_);
    return SUCCESS;
}
