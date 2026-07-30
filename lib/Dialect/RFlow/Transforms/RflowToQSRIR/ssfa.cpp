//
// Created by tanneberger on 7/29/26.
//

#include "llvm/Support/GraphWriter.h"
#include "rflow-mlir/Dialect/RFlow/Transforms/RflowToQSRIR/ssfa.hpp"
#include "rflow-mlir/Dialect/RFlow/Transforms/RflowToQSRIR/reactor_dag.hpp"

auto SSFA::generate_dot_file() -> std::string {
  std::string out;
  llvm::raw_string_ostream os(out);
  llvm::WriteGraph(os, this, /*ShortNames=*/false, "SSFA");
  return out;
}

auto SSFA::generate_static_schedule() -> StaticSchedule {
  StaticSchedule static_schedule;
  std::sort(owned_nodes_.begin(), owned_nodes_.end());
  std::vector<StaticScheduleNode*> sync_nodes;

  for (const auto& node : owned_nodes_) {
    auto sync_node = static_schedule.makeSyncNode(node->getOffset());
    sync_nodes.push_back(sync_node);
  }

  // add last trailing node

  auto sync_node = static_schedule.makeSyncNode(owned_nodes_.back()->getOffset() + std::chrono::nanoseconds{1});
  sync_nodes.push_back(sync_node);

  // Here we add all the nodes to the final static schedule dag, we add so-called sync nodes, which model th progress
  // of logical time.
  std::size_t i = 0;
  for (const auto& node : owned_nodes_) {
    auto leading_node = sync_nodes[i];
    auto trailing_node = sync_nodes[i + 1];

    for (auto reactor_dag_node : node->getNodes()) {
      if (!reactor_dag_node->is_reaction()) {
        continue;
      }
      auto reaction_node = static_schedule.makeReactionNode(std::make_pair(
          reactor_dag_node->get_value<mlir::rflow::ReactionOp>(), reactor_dag_node->get_reactor_instance()));

      static_schedule.makeEdge(*leading_node, *reaction_node);
      static_schedule.makeEdge(*reaction_node, *trailing_node);
      static_schedule.makeEdge(*leading_node, *trailing_node);
    }

    i++;
  }

  for (const auto& node : owned_nodes_) {
    std::vector<ReactorInstance> handled_reactors;
    for (auto reactor_dag_node : node->getNodes()) {
      if (reactor_dag_node->is_reaction()) {
        auto reactor_instance = reactor_dag_node->get_reactor_instance();

        if (std::find(handled_reactors.begin(), handled_reactors.end(), reactor_instance) == handled_reactors.end()) {
          std::vector<mlir::rflow::ReactionOp*> reactions_ops_{};

          for (auto& op : reactor_instance.current_reactor().getBody().getOps()) {
            if (auto contained_reaction_op = llvm::dyn_cast<mlir::rflow::ReactionOp>(op)) {
              reactions_ops_.push_back(&contained_reaction_op);
            }
          }

          // The purpose is to enforce the ordering of reactions inside a reactor, so that a reaction with a lower index
          // always executes bevor a reaction with a larger index.
          for (auto i = 0; i < reactions_ops_.size() - 1; i++) {
            auto search_node_1 = new StaticScheduleNode(std::make_pair(*reactions_ops_[i], reactor_instance));
            auto found_node_1 = *static_schedule.findNode(*search_node_1);

            auto search_node_2 = new StaticScheduleNode(std::make_pair(*reactions_ops_[i + 1], reactor_instance));
            auto found_node_2 = *static_schedule.findNode(*search_node_2);

            static_schedule.makeEdge(*found_node_1, *found_node_2);
          }
        }

        auto reaction_op = reactor_dag_node->get_value<mlir::rflow::ReactionOp>();

        auto source_node = new StaticScheduleNode(std::make_pair(reaction_op, reactor_instance));
        auto found_source_node = *static_schedule.findNode(*source_node);

        // Second we add all the data dependencies between reactions
        for (auto edge : reactor_dag_node->getEdges()) {
          auto target_node = edge->getTargetNode();

          auto static_schedule_target_node = new StaticScheduleNode(
              std::make_pair(target_node.get_value<mlir::rflow::ReactionOp>(), target_node.get_reactor_instance()));
          auto static_schedule_found_target_node = *static_schedule.findNode(*static_schedule_target_node);

          static_schedule.makeEdge(*found_source_node, *static_schedule_found_target_node);
        }
      }
    }
  }

  return static_schedule;
}