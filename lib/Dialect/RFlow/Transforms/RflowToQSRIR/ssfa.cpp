//
// Created by tanneberger on 7/29/26.
//

#include "llvm/Support/GraphWriter.h"
#include "rflow-mlir/Dialect/RFlow/Transforms/RflowToQSRIR/reactor_dag.hpp"
#include "rflow-mlir/Dialect/RFlow/Transforms/RflowToQSRIR/ssfa.hpp"

#include <algorithm>
#include <ranges>

auto SSFA::generate_dot_file() -> std::string {
  std::string out;
  llvm::raw_string_ostream os(out);
  llvm::WriteGraph(os, this, /*ShortNames=*/false, "SSFA");
  return out;
}

auto SSFA::generate_static_schedule() -> StaticSchedule {
  StaticSchedule static_schedule;

  // Sort by logical time, not by pointer address.
  std::ranges::sort(owned_nodes_, [](const auto& a, const auto& b) { return a->getOffset() < b->getOffset(); });

  // Create N+1 sync nodes — one before and one after each time step — so that
  // every reaction is bounded: sync_t → reaction → sync_{t+1}.
  std::vector<StaticScheduleNode*> sync_nodes;
  for (const auto& node : owned_nodes_)
    sync_nodes.push_back(static_schedule.makeSyncNode(node->getOffset()));

  // Trailing fence node after the last time step.
  auto last_offset = owned_nodes_.back()->getOffset() + std::chrono::nanoseconds{1};
  sync_nodes.push_back(static_schedule.makeSyncNode(last_offset));

  // Pass 1: task nodes, sync→task→sync edges, direct sync→sync edges.
  std::size_t idx = 0;
  for (const auto& node : owned_nodes_) {
    auto* leading = sync_nodes[idx];
    auto* trailing = sync_nodes[idx + 1];

    for (const ReactorDAGNode* dag_node : node->getNodes()) {
      if (!dag_node->is_reaction())
        continue;
      auto* task = static_schedule.makeTaskNode(
          {dag_node->get_value<mlir::rflow::ReactionOp>(), dag_node->get_reactor_instance()});
      static_schedule.makeEdge(*leading, *task);
      static_schedule.makeEdge(*task, *trailing);
    }

    // Direct edge ensures sync nodes are connected even when no reactions fire.
    static_schedule.makeEdge(*leading, *trailing);
    idx++;
  }

  // Pass 2: intra-reactor ordering and data dependencies.
  idx = 0;
  for (const auto& node : owned_nodes_) {
    std::vector<ReactorInstance> handled_reactors;

    for (const ReactorDAGNode* dag_node : node->getNodes()) {
      if (!dag_node->is_reaction())
        continue;

      const auto& reactor_instance = dag_node->get_reactor_instance();

      // Intra-reactor ordering: enforce body-declaration order among reactions
      // of the same reactor that are both present in this time step.
      if (std::find(handled_reactors.begin(), handled_reactors.end(), reactor_instance) == handled_reactors.end()) {
        handled_reactors.push_back(reactor_instance);

        // Collect body-ordered reactions from the reactor definition.
        std::vector<mlir::rflow::ReactionOp> body_reactions;
        for (auto reaction_op : reactor_instance.current_reactor().getBody().front().getOps<mlir::rflow::ReactionOp>())
          body_reactions.push_back(reaction_op);

        // Filter to those that are actually in the static schedule (this time step).
        std::vector<StaticScheduleNode*> ordered_tasks;
        for (auto reaction_op : body_reactions) {
          StaticScheduleNode key({reaction_op, reactor_instance});
          auto it = static_schedule.findNode(key);
          if (it != static_schedule.end())
            ordered_tasks.push_back(*it);
        }

        // Chain them in declaration order.
        for (std::size_t j = 0; j + 1 < ordered_tasks.size(); j++)
          static_schedule.makeEdge(*ordered_tasks[j], *ordered_tasks[j + 1]);
      }

      // Data dependencies: copy ReactorDAG producer→consumer edges.
      auto reaction_op = dag_node->get_value<mlir::rflow::ReactionOp>();
      StaticScheduleNode source_key({reaction_op, reactor_instance});
      auto source_it = static_schedule.findNode(source_key);
      if (source_it == static_schedule.end())
        continue;

      for (auto* edge : dag_node->getEdges()) {
        const ReactorDAGNode& target = edge->getTargetNode();
        if (!target.is_reaction())
          continue;
        StaticScheduleNode target_key({target.get_value<mlir::rflow::ReactionOp>(), target.get_reactor_instance()});
        auto target_it = static_schedule.findNode(target_key);
        if (target_it == static_schedule.end())
          continue;
        static_schedule.makeEdge(**source_it, **target_it);
      }
    }
    idx++;
  }

  return static_schedule;
}
