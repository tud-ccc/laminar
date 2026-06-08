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

auto CodeGenMakefile::generate(const std::string& federate_name) -> mlir::LogicalResult {
  auto base_path = rflow_context_->get_deployment_path();
  base_path.append(federate_name);
  auto makefile_path = base_path;
  makefile_path.append("Makefile");

  std::cout << "Generating: " << makefile_path << "\n";

  std::error_code ec;
  llvm::raw_fd_ostream makefile(makefile_path.string(), ec, llvm::sys::fs::OF_Text);

  if (ec) {
    llvm::errs() << "error: cannot create output file '" << makefile_path.string()
                 << "': " << ec.message() << "\n";
    return mlir::failure();
  }
  makefile << "# Makefile generated for Connections\n";
  makefile << "LFC_GEN_SOURCES = \\\n";
  for (auto source_path : rflow_context_->get_source_files())
    makefile << "    " << source_path.string() << " \\\n";
  makefile << llvm::formatv("    {0}/lf_start.c\n",
                            std::filesystem::relative(base_path.string(), rflow_context_->get_home_path()).string());
  makefile << "LFC_GEN_COMPILE_DEFS = \\\n";
  makefile << "RUNTIME_PATH = $(CURDIR)/reactor-uc";

  return mlir::success();
}