//
// Created by tanneberger on 7/22/26.
//

#include "rflow-mlir/Dialect/RFlow/Transforms/RFlowToQSRIR/hyperperiod.hpp"

#include "mlir/IR/SymbolTable.h"
#include "llvm/ADT/TypeSwitch.h"

using namespace mlir;

void HyperperiodExplorer::analyze_add_nodes(ReactorInstance reactor_instance) {
  auto reactor_op = reactor_instance.current_reactor();

  for (auto& op : reactor_op.getBody().front()) {
    llvm::TypeSwitch<mlir::Operation*>(&op)
        .Case<mlir::rflow::TimerOp>([&](auto timer_op) {
          auto node = new (allocator_) ReactorDAGNode(reactor_instance, timer_op);
          program_dag_.addNode(*node);
        })
        .Case<mlir::rflow::StartupOp>([&](auto startup_op) {
          auto node = new (allocator_) ReactorDAGNode(reactor_instance, startup_op);
          program_dag_.addNode(*node);
        })
        .Case<mlir::rflow::ShutdownOp>([&](auto shutdown_op) {
          auto node = new (allocator_) ReactorDAGNode(reactor_instance, shutdown_op);
          program_dag_.addNode(*node);
        })
        .Case<mlir::rflow::ActionOp>(
            [&](auto action) { action.emitWarning("actions are ignored in hyperperiod analysis"); })
        .Case<mlir::rflow::ReactionOp>([&](auto reaction_op) {
          auto node = new (allocator_) ReactorDAGNode(reactor_instance, reaction_op);
          program_dag_.addNode(*node);
        })
        .Case<mlir::rflow::InstanceOp>([&](auto inst) {
          auto* resolved = mlir::SymbolTable::lookupSymbolIn(*module_, inst.getReactorTypeAttr());
          if (auto child_reactor = dyn_cast_or_null<mlir::rflow::ReactorOp>(resolved)) {
            ReactorInstance child_instance = reactor_instance;
            child_instance.add(inst, child_reactor);
            analyze_add_nodes(child_instance);
          } else {
            inst.emitError("cannot resolve reactor type '") << inst.getReactorType() << "'";
          }
        })
        .Case<mlir::rflow::ConnectOp>([&](auto) {})
        .Default([&](auto) {});
  }
}

void HyperperiodExplorer::analyze_add_connections() {

  auto find_data_type = [](rflow::ReactionOp& upstream_reaction_op,
                           rflow::ReactionOp& downstream_reaction_op) -> mlir::Type {
    for (auto upstream_type : upstream_reaction_op.getEffecttypes()) {
      if (auto output_port_type = llvm::dyn_cast<rflow::OutputType>(upstream_type.getType())) {
        auto output_port_element_type = output_port_type.getElementType();
        for (auto downstream_type : downstream_reaction_op.getSourcetypes()) {
          if (auto input_port_type = llvm::dyn_cast<rflow::InputType>(downstream_type.getType())) {
            auto input_port_element_type = input_port_type.getElementType();

            if (input_port_element_type == output_port_element_type) {
              return input_port_element_type;
            }
          }
        }
      }
    }
    upstream_reaction_op.dump();
    downstream_reaction_op.dump();
    assert(false && "unknown reaction type");
  };

  for (ReactorDAGNode* node : program_dag_) {
    auto reactor_instance = node->get_reactor_instance();
    if (node->is_reaction()) {
      auto reaction_op = node->get_value<rflow::ReactionOp>();

      for (auto& upstream_reaction :
           rflow::analysis::findUpstreamReactionsFromReaction(reactor_instance, reaction_op, *module_)) {
        auto upstream_reaction_op = mlir::dyn_cast<rflow::ReactionOp>(upstream_reaction.reaction_op);
        assert(upstream_reaction_op != nullptr);

        ReactorDAGNode key(upstream_reaction.reactor_instance, upstream_reaction_op);
        auto source_it = program_dag_.findNode(key);
        assert(source_it != program_dag_.end());

        auto edge = new (allocator_) ReactorDAGEdge(*node);
        edge->set_delay(upstream_reaction.total_delay);
        edge->set_data_type(find_data_type(upstream_reaction_op, reaction_op));
        program_dag_.connect(**source_it, *node, *edge);
      }

      auto sources = reaction_op.getSources();
      auto source_types = reaction_op.getSourcetypes();

      auto dependency_generator = [&](auto operation) {
        ReactorDAGNode key(node->get_reactor_instance(), operation);
        auto source_it = program_dag_.findNode(key);
        if (source_it == program_dag_.end())
          return;

        auto edge = new (allocator_) ReactorDAGEdge(*node);

        edge->set_delay(std::chrono::nanoseconds::zero());
        program_dag_.connect(**source_it, *node, *edge);
      };

      for (auto [src_attr, src_val] : llvm::zip(sources, source_types)) {
        auto src_type = src_val.getType();
        if (isa<mlir::rflow::TimerType>(src_type)) {
          if (auto timer_op = llvm::dyn_cast<mlir::rflow::TimerOp>(src_val.getDefiningOp()))
            dependency_generator(timer_op);
        } else if (isa<mlir::rflow::StartupType>(src_type)) {
          if (auto startup_op = llvm::dyn_cast<mlir::rflow::StartupOp>(src_val.getDefiningOp()))
            dependency_generator(startup_op);
        } else if (isa<mlir::rflow::ShutdownType>(src_type)) {
          if (auto shutdown_op = llvm::dyn_cast<mlir::rflow::ShutdownOp>(src_val.getDefiningOp()))
            dependency_generator(shutdown_op);
        }
      }
    }
  }
}

auto HyperperiodExplorer::analyze() -> StaticSchedule {
  StaticSchedule static_schedule;
  module_->walk([&](mlir::rflow::DeploymentOp deployment_op) {
    mlir::SymbolTable symbolTable(*module_);
    for (auto& op : deployment_op.getBody().front()) {
      if (auto instance_op = llvm::dyn_cast<mlir::rflow::InstanceOp>(&op)) {
        auto target_reference = instance_op.getReactorTypeAttr();
        mlir::Operation* resolvedOp = symbolTable.lookup(target_reference.getValue());
        if (const auto reactor_op = llvm::dyn_cast_or_null<mlir::rflow::ReactorOp>(resolvedOp)) {
          ReactorInstance reactor_instance_next;
          reactor_instance_next.add(instance_op, reactor_op);
          analyze_add_nodes(reactor_instance_next);
        }
      }
    }
    analyze_add_connections();
    llvm::errs() << program_dag_.generate_dot_file();
    auto ssfa = program_dag_.simulate();
    llvm::errs() << ssfa.generate_dot_file();
    static_schedule = ssfa.generate_static_schedule();
  });

  llvm::errs() << static_schedule.generate_dot_file();
  return static_schedule;
}
