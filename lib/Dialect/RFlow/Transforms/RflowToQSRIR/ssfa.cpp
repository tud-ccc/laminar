//
// Created by tanneberger on 7/28/26.
//

#include "rflow-mlir/Dialect/RFlow/Transforms/RflowToQSRIR/ssfa.hpp"
#include "llvm/Support/GraphWriter.h"

auto ProgramDAG::generate_dot_file() -> std::string {
  std::string out;
  llvm::raw_string_ostream os(out);
  llvm::WriteGraph(os, this, /*ShortNames=*/false, "Program DAG");
  return out;
}
