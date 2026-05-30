//
// Created by tanneberger on 5/27/26.
//

#include "rflow-mlir/Target/ReactorUC/elements/federate.hpp"

#include "rflow-mlir/Target/ReactorUC/elements/cmake.hpp"
#include "rflow-mlir/Target/ReactorUC/elements/instance.hpp"
#include "rflow-mlir/Target/ReactorUC/elements/make.hpp"

#include "llvm/Support/FileSystem.h"
#include "llvm/Support/raw_ostream.h"

#include <fstream>

auto CodeGenFederate::generate() -> code_gen_status {
  std::cout << base_path_ << std::endl;
  std::cout << instance_op_.getSymName().str() << std::endl;
  std::filesystem::create_directories(base_path_);

  auto instance_generator = CodeGenInstance(instance_op_, rflow_context_, base_path_);
  instance_generator.generate_child();

  auto makefile_generator = CodeGenMakefile(rflow_context_);
  makefile_generator.generate(federate_name_);

  auto cmakefile_generator = CodeGenCMakefile(rflow_context_);
  cmakefile_generator.generate(federate_name_);

  rflow_context_->reset();
  return SUCCESS;
}