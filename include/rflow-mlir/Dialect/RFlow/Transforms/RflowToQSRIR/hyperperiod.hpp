//
// Created by tanneberger on 7/22/26.
//

#ifndef RFLOW_MLIR_HYPERPERIOD_HPP
#define RFLOW_MLIR_HYPERPERIOD_HPP

#include "ssfa.hpp"
#include "rflow-analysis/elements/upstream.hpp"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"

#include <chrono>
#include <map>
#include <string>
#include <vector>
#include <llvm/IR/Module.h>

class HyperperiodExplorer {
private:
  mlir::ModuleOp* module_;
  ProgramDAG program_dag_;
  llvm::BumpPtrAllocator allocator_;

  void analyze_add_nodes(ReactorInstance reactor_instance);
  void analyze_add_connections();

public:
  explicit HyperperiodExplorer(mlir::ModuleOp* module) noexcept
      : module_(module) {}

  void analyze();
};

#endif // RFLOW_MLIR_HYPERPERIOD_HPP
