//
// Created by tanneberger on 5/29/26.
//

#include "rflow-mlir/Target/ReactorUC/elements/make.hpp"

#include "llvm/ADT/TypeSwitch.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/FormatVariadic.h"
#include "llvm/Support/raw_ostream.h"

#include <iostream>
#include <llvm/IR/Type.h>

auto CodeGenMakefile::generate() -> code_gen_status
{
    auto base_path = rflow_context_->get_base_path();
    auto header_file_path = base_path.append("Makefile");
    rflow_context_->register_header_file(header_file_path);
    std::cout << "Generating: " << header_file_path << "\n";

    std::error_code ec;
    llvm::raw_fd_ostream makefile(
        header_file_path.string(),
        ec,
        llvm::sys::fs::OF_Text);

    if (ec) {
        llvm::errs() << "Could not open file: " << header_file_path
                     << " with error: " << ec.message() << "\n";
        llvm::report_fatal_error("Cannot create and open file!");
    }
    makefile << "# Makefile generated for Connections\n";
    makefile << "LFC_GEN_SOURCES = \\";
    for (auto source_path : rflow_context_->get_source_files())
        makefile << "    " << source_path.string() << " \\\n";
    makefile << "    lf_start.c\n";
    makefile << "LFC_GEN_COMPILE_DEFS = \\\n";
    makefile << "RUNTIME_PATH = $(CURDIR)/reactor-uc";

    return SUCCESS;
}