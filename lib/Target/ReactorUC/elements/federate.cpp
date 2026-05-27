//
// Created by tanneberger on 5/27/26.
//

#include "rflow-mlir/Target/ReactorUC/elements/federate.hpp"

#include "llvm/Support/FileSystem.h"
#include "llvm/Support/raw_ostream.h"

#include <format>
#include <fstream>

auto CodeGenFederate::generate() -> code_gen_status
{
    std::filesystem::create_directories(base_path_);

    auto reactor_generator =
        CodeGenReactor(reactor_op_, module_op_, base_path_);
    reactor_generator.generate_header_file();
    reactor_generator.generate_c_file();
    reactor_generator.generate_children();
    return SUCCESS;
}