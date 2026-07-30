//
// Created by tanneberger on 7/22/26.
//

#ifndef RFLOW_MLIR_HYPERPERIOD_HPP
#define RFLOW_MLIR_HYPERPERIOD_HPP

#include "reactor_dag.hpp"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"

class HyperperiodExplorer {
private:
  mlir::ModuleOp* module_;
  ReactorDAG program_dag_;
  llvm::BumpPtrAllocator allocator_;

  void analyze_add_nodes(ReactorInstance reactor_instance);
  void analyze_add_connections();

public:
  explicit HyperperiodExplorer(mlir::ModuleOp* module) noexcept
      : module_(module) {}

  auto analyze() -> StaticSchedule;
};

#endif // RFLOW_MLIR_HYPERPERIOD_HPP
