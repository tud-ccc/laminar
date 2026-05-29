//
// Created by tanneberger on 5/27/26.
//

#include "rflow-mlir/Target/ReactorUC/elements/federate.hpp"

#include "rflow-mlir/Target/ReactorUC/elements/cmake.hpp"
#include "rflow-mlir/Target/ReactorUC/elements/make.hpp"

#include "llvm/Support/FileSystem.h"
#include "llvm/Support/raw_ostream.h"

#include <fstream>

auto CodeGenFederate::generate() -> code_gen_status
{
    std::filesystem::create_directories(base_path_);

    auto reactor_generator =
        CodeGenReactor(reactor_op_, rflow_context_, base_path_);
    reactor_generator.generate_header_file();
    reactor_generator.generate_c_file();
    reactor_generator.generate_children();

    auto makefile_generator = CodeGenMakefile(rflow_context_);
    makefile_generator.generate(federate_name_);

    auto cmakefile_generator = CodeGenCMakefile(rflow_context_);
    cmakefile_generator.generate(federate_name_);

    rflow_context_->reset();
    return SUCCESS;
}