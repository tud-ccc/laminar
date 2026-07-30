//
// Created by tanneberger on 7/30/26.
//

#include "rflow-mlir/Dialect/RFlow/Transforms/RflowToQSRIR/static_schedule_dag.hpp"
#include "llvm/Support/GraphWriter.h"

auto StaticSchedule::generate_dot_file() -> std::string {
  std::string out;
  llvm::raw_string_ostream os(out);
  llvm::WriteGraph(os, this, /*ShortNames=*/false, "Static Schedule");
  return out;
}

auto StaticSchedule::generate_files() -> std::string { return {}; }
