//
// Created by tanneberger on 7/22/26.
//

#include "rflow-mlir/Dialect/RFlow/Transforms/RflowToQSRIR/hyperperiod.hpp"

#include "mlir/IR/SymbolTable.h"
#include "rflow-analysis/elements/reaction.hpp"

#include "llvm/ADT/TypeSwitch.h"

#include <limits>
#include <numeric>

using namespace mlir;

void HyperperiodExplorer::analyze_add_nodes(ReactorInstance reactor_instance) {
  auto reactor_op = reactor_instance.current_reactor();
  auto instance_op = reactor_instance.current_instance();

  for (auto& op : reactor_op.getBody().front()) {
    llvm::errs() << "handeling:\n";
    op.dump();
    llvm::TypeSwitch<mlir::Operation*>(&op)
        .Case<mlir::rflow::TimerOp>([&](auto timer_op) {
          auto node = new (allocator_) SSFANode(reactor_instance, timer_op);
          program_dag_.addNode(*node);
        })
        .Case<mlir::rflow::StartupOp>([&](auto startup_op) {
          auto node = new (allocator_) SSFANode(reactor_instance, startup_op);
          program_dag_.addNode(*node);
        })
        .Case<mlir::rflow::ShutdownOp>([&](auto shutdown_op) {
          auto node = new (allocator_) SSFANode(reactor_instance, shutdown_op);
          program_dag_.addNode(*node);
        })
        .Case<mlir::rflow::ActionOp>(
            [&](auto action) { action.emitWarning("actions are ignored in hyperperiod analysis"); })
        .Case<mlir::rflow::ReactionOp>([&](auto reaction_op) {
          auto node = new (allocator_) SSFANode(reactor_instance, reaction_op);
          program_dag_.addNode(*node);
        })
        .Case<mlir::rflow::InstanceOp>([&](auto inst) {
          auto* resolved = mlir::SymbolTable::lookupSymbolIn(*module_, inst.getReactorTypeAttr());
          if (auto child_reactor = dyn_cast_or_null<mlir::rflow::ReactorOp>(resolved)) {
            ReactorInstance reactor_instance_next = reactor_instance;
            reactor_instance_next.add(inst, child_reactor);
            analyze_add_nodes(reactor_instance_next);
            llvm::errs() << reactor_instance_next.to_string() << "\n";
          } else {
            inst.emitError("cannot resolve reactor type '") << inst.getReactorType() << "'";
          }
        })
        .Case<mlir::rflow::ConnectOp>([&](auto) {
          // Connections are resolved later via upstream tracing.
        })
        .Default([&](auto) {});
  }
}
void HyperperiodExplorer::analyze_add_connections() {
  for (SSFANode* node : program_dag_) {
    if (node->is_reaction()) {
      auto reactor_instance = node->get_reactor_instance();
      auto reaction_op = std::get<rflow::ReactionOp>(node->get_value());
      llvm::errs() << reactor_instance.to_string() << "\n";
      for (auto& upstream_reaction :
           rflow::analysis::findUpstreamReactionsFromReaction(reactor_instance, reaction_op, *module_)) {
        upstream_reaction.reaction_op->dump();

        auto upstream_reaction_op = mlir::dyn_cast<rflow::ReactionOp>(upstream_reaction.reaction_op);
        if (!upstream_reaction_op) {
          llvm::errs() << "WARNING: upstream is not a ReactionOp, skipping\n";
          continue;
        }

        SSFANode key(upstream_reaction.reactor_instance, upstream_reaction_op);
        auto source_it = program_dag_.findNode(key);
        if (source_it == program_dag_.end()) {
          llvm::errs() << "WARNING: upstream node not found in DAG: " << upstream_reaction.reactor_instance.to_string()
                       << "\n";
          continue;
        }

        auto edge = new (allocator_) SSFAEdge(*node);
        edge->set_delay(upstream_reaction.total_delay);
        program_dag_.connect(**source_it, *node, *edge);
        llvm::errs() << upstream_reaction.reactor_instance.to_string() << "\n";
      }
    }
  }
}
void HyperperiodExplorer::analyze() {

  module_->walk([&](mlir::rflow::DeploymentOp deployment_op) {
    mlir::SymbolTable symbolTable(*module_);
    for (auto& region : deployment_op->getRegions()) {
      for (auto& block : region.getBlocks()) {
        for (auto& op : block.getOperations()) {
          op.dump();
          if (auto instance_op = llvm::dyn_cast<mlir::rflow::InstanceOp>(&op)) {
            auto target_reference = instance_op.getReactorTypeAttr();
            mlir::Operation* resolvedOp = symbolTable.lookup(target_reference.getValue());
            if (const auto reactor_op = llvm::dyn_cast_or_null<mlir::rflow::ReactorOp>(resolvedOp)) {
              ReactorInstance reactor_instance_next = ReactorInstance();
              reactor_instance_next.add(instance_op, reactor_op);
              analyze_add_nodes(reactor_instance_next);
            }
          }
        }
      }
    }
    analyze_add_connections();
  });
}
