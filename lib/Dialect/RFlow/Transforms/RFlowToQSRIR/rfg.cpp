//
// Created by tanneberger on 7/30/26.
//

#include "rflow-mlir/Dialect/RFlow/Transforms/RFlowToQSRIR/rfg.hpp"
#include "rflow-mlir/Dialect/RFlow/Transforms/RFlowToQSRIR/ssfa.hpp"

#include "llvm/Support/GraphWriter.h"

#include "mlir/Dialect/LLVMIR/LLVMDialect.h"
#include "mlir/Dialect/LLVMIR/LLVMTypes.h"
#include "mlir/IR/Builders.h"
#include "mlir/IR/BuiltinOps.h"
#include "mlir/IR/Location.h"
#include "mlir/IR/MLIRContext.h"
#include "mlir/Dialect/Func/IR/FuncOps.h"

#include "rflow-mlir/Dialect/QSRIR/IR/QSRIROps.h"

#include <mlir/Dialect/Func/IR/FuncOps.h.inc>

void ReactionFiringGraph::assign_cores(std::size_t max_cores) {
  std::function<void(ReactionFiringNode*, std::size_t)> greed_assigned_decent = [&](ReactionFiringNode* node,
                                                                                    std::size_t core) {
    for (auto edge : node->getEdges()) {
      auto downstream_node = edge->getTargetNode();

      if (downstream_node.get_core() == -1 && downstream_node.get_type() == RFGNodeType::FIRING) {
        auto reaction_name = downstream_node.get_reaction().second.to_string("_") +
                             downstream_node.get_reaction().first.getSymName()->str();
        llvm::errs() << "assigning core:" << reaction_name << " = " << core << "\n";
        downstream_node.assign_core(core);
        greed_assigned_decent(&downstream_node, core);
        break;
      }
    }
  };

  std::size_t current_core = 0;
  for (auto node : *this) {
    if (node->get_core() == -1) {
      // greed_assigned_decent(node, current_core);
      current_core = (current_core + 1) % max_cores;
      if (node->get_type() == RFGNodeType::FIRING) {
        node->assign_core(current_core);
      } else if (node->get_type() == RFGNodeType::INIT) {
        node->assign_core(0);
      }
    }
  }
}
auto ReactionFiringGraph::generate_dot_file() -> std::string {
  std::string out;
  llvm::raw_string_ostream os(out);
  llvm::WriteGraph(os, this, /*ShortNames=*/false, "Static Schedule");
  return out;
}
