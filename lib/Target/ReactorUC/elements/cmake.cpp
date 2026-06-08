//
// Created by tanneberger on 5/29/26.
//

#include "rflow-mlir/Target/ReactorUC/elements/cmake.hpp"

#include "llvm/Support/Debug.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/FormatVariadic.h"
#include "llvm/Support/raw_ostream.h"

#define DEBUG_TYPE "reactor-uc-codegen"

auto CodeGenCMakefile::generate(const std::string& federate_name) -> mlir::LogicalResult {
  auto base_path = rflow_context_->get_deployment_path();
  base_path.append(federate_name);
  auto cmakefile_path = base_path;
  cmakefile_path.append("Include.cmake");

  LLVM_DEBUG(llvm::dbgs() << "Generating: " << cmakefile_path.string() << "\n");

  std::error_code ec;
  llvm::raw_fd_ostream cmakefile(cmakefile_path.string(), ec, llvm::sys::fs::OF_Text);

  if (ec) {
    llvm::errs() << "error: cannot create output file '" << cmakefile_path.string() << "': " << ec.message() << "\n";
    return mlir::failure();
  }

  cmakefile << "set(LFC_GEN_SOURCES\n";
  for (auto source_path : rflow_context_->get_source_files()) {
    cmakefile << "    ${CMAKE_CURRENT_LIST_DIR}/" << source_path.string() << "\n";
  }
  cmakefile << "    ${CMAKE_CURRENT_LIST_DIR}/"
            << std::filesystem::relative(base_path.string(), rflow_context_->get_home_path()).string()
            << "/lf_start.c\n";
  cmakefile << ")\n";
  cmakefile << "set(LFC_GEN_COMPILE_DEFS\n";
  cmakefile << ")\n";
  cmakefile << "set(LFC_GEN_MAIN \"${CMAKE_CURRENT_LIST_DIR}/lf_main.c\")\n";
  cmakefile << "set(RUNTIME_PATH ${CMAKE_CURRENT_LIST_DIR}/reactor-uc)\n";
  cmakefile << "set(LFC_GEN_INCLUDE_DIRS ${CMAKE_CURRENT_LIST_DIR})\n";

  return mlir::success();
}