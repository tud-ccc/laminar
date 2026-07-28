//
// Created by tanneberger on 7/28/26.
//

#include "rflow-mlir/Dialect/RFlow/Transforms/RflowToQSRIR/ssfa.hpp"

auto ProgramDAG::generate_dot_file() -> std::string {
  std::string out;
  /*llvm::errs() << "HyperperiodSimulator::generate_dot_file()\n";
  llvm::errs() << std::to_string(triggers_.size()) << "\n";
  llvm::errs() << std::to_string(reactions_.size()) << "\n";
  for (auto trigger : triggers_) {
    for (auto downstream : trigger.downstream_reactions_) {
      out += trigger.qualified_name + " -> " + reactions_.at(downstream).qualified_name + "\n";
    }
  }

  for (auto reaction : reactions_) {
    for (auto downstream : reaction.downstream_reactions_) {
      out += reaction.qualified_name + " -> " + reactions_.at(downstream.first).qualified_name + "\n";
    }
  }*/

  return out;
}