//
// Created by tanneberger on 7/22/26.
//

#ifndef RFLOW_MLIR_HYPERPERIOD_HPP
#define RFLOW_MLIR_HYPERPERIOD_HPP

#include "rsg.hpp"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"

class RFlowToRSG {
private:
  mlir::ModuleOp* module_;
  ReactorStructureGraph rsg_;
  llvm::BumpPtrAllocator allocator_;

  void analyze_add_nodes(ReactorInstance reactor_instance);
  void analyze_add_connections();

public:
  explicit RFlowToRSG(mlir::ModuleOp* module) noexcept
      : module_(module) {}

  auto analyze() -> ReactorStructureGraph;
};

#endif // RFLOW_MLIR_HYPERPERIOD_HPP
