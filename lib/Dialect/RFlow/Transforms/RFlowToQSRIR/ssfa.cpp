//
// Created by tanneberger on 7/29/26.
//

#include "llvm/Support/GraphWriter.h"
#include "rflow-mlir/Dialect/RFlow/Transforms/RFlowToQSRIR/rsg.hpp"
#include "rflow-mlir/Dialect/RFlow/Transforms/RFlowToQSRIR/ssfa.hpp"

#include <algorithm>
#include <ranges>
#include <unordered_map>

auto SSFA::generate_dot_file() -> std::string {
  std::string out;
  llvm::raw_string_ostream os(out);
  llvm::WriteGraph(os, this, /*ShortNames=*/false, "SSFA");
  return out;
}

auto SSFA::generate_static_schedule() -> ReactionFiringGraph {
  ReactionFiringGraph static_schedule;

  // Sort by logical time, not by pointer address.
  std::ranges::sort(owned_nodes_, [](const auto& a, const auto& b) { return a->getOffset() < b->getOffset(); });

  // Create N+1 sync nodes — one before and one after each time step — so that
  // every reaction is bounded: sync_t → reaction → sync_{t+1}.
  std::vector<ReactionFiringNode*> sync_nodes;
  for (const auto& node : owned_nodes_) {
    auto static_schedule_node = static_schedule.makeSyncNode(node->getOffset());
    static_schedule_node->assign_logical_time(node->getOffset());
    sync_nodes.push_back(static_schedule_node);
  }
  // Trailing fence node after the last time step.
  auto last_offset = owned_nodes_.back()->getOffset() + std::chrono::nanoseconds{1};
  sync_nodes.push_back(static_schedule.makeSyncNode(last_offset));

  // Per-time-step map: ReactorDAGNode* → task node for that firing.
  // Keyed by dag_node pointer (unique within a time step).
  using TaskMap = std::unordered_map<const ReactorStructureNode*, ReactionFiringNode*>;
  std::vector<TaskMap> task_maps(owned_nodes_.size());

  // Pass 1: task nodes, sync→task→sync edges, direct sync→sync edges.
  for (std::size_t idx = 0; idx < owned_nodes_.size(); idx++) {
    auto* leading = sync_nodes[idx];
    auto* trailing = sync_nodes[idx + 1];

    for (const ReactorStructureNode* dag_node : owned_nodes_[idx]->getNodes()) {
      if (!dag_node->is_reaction())
        continue;
      auto* task = static_schedule.makeTaskNode(
          {dag_node->get_value<mlir::rflow::ReactionOp>(), dag_node->get_reactor_instance()});
      task_maps[idx][dag_node] = task;
      task->assign_logical_time(leading->get_logical_time());
      static_schedule.makeEdge(*leading, *task, ReactionFiringEdgeType::SYNC_DEP);
      static_schedule.makeEdge(*task, *trailing, ReactionFiringEdgeType::SYNC_DEP);
    }

    // Direct edge ensures sync nodes are connected even when no reactions fire.
    static_schedule.makeEdge(*leading, *trailing, ReactionFiringEdgeType::SYNC_DEP);
  }

  // Pass 2: intra-reactor ordering and data dependencies.
  for (std::size_t idx = 0; idx < owned_nodes_.size(); idx++) {
    auto& task_map = task_maps[idx];

    // Group reaction dag_nodes by reactor instance (linear search — small N).
    using Group = std::pair<ReactorInstance, std::vector<const ReactorStructureNode*>>;
    std::vector<Group> reactor_groups;
    for (const ReactorStructureNode* dag_node : owned_nodes_[idx]->getNodes()) {
      if (!dag_node->is_reaction())
        continue;
      const auto& ri = dag_node->get_reactor_instance();
      auto it =
          std::find_if(reactor_groups.begin(), reactor_groups.end(), [&ri](const Group& g) { return g.first == ri; });
      if (it == reactor_groups.end())
        reactor_groups.push_back({ri, {dag_node}});
      else
        it->second.push_back(dag_node);
    }

    // Intra-reactor ordering: sort by body-declaration order, then chain.
    for (auto& [ri, dag_nodes] : reactor_groups) {
      if (dag_nodes.size() < 2)
        continue;
      std::stable_sort(dag_nodes.begin(), dag_nodes.end(),
                       [](const ReactorStructureNode* a, const ReactorStructureNode* b) {
                         auto op_a = a->get_value<mlir::rflow::ReactionOp>();
                         auto op_b = b->get_value<mlir::rflow::ReactionOp>();
                         return op_a.getOperation()->isBeforeInBlock(op_b.getOperation());
                       });
      for (std::size_t j = 0; j + 1 < dag_nodes.size(); j++) {
        auto* src = task_map.count(dag_nodes[j]) ? task_map[dag_nodes[j]] : nullptr;
        auto* tgt = task_map.count(dag_nodes[j + 1]) ? task_map[dag_nodes[j + 1]] : nullptr;
        if (src && tgt)
          static_schedule.makeEdge(*src, *tgt, ReactionFiringEdgeType::ORDERING_DEP);
      }
    }

    // Data dependencies: copy ReactorDAG producer→consumer edges within this
    // time step (cross-step ordering is already handled by sync nodes).
    for (const ReactorStructureNode* dag_node : owned_nodes_[idx]->getNodes()) {
      if (!dag_node->is_reaction())
        continue;
      auto src_it = task_map.find(dag_node);
      if (src_it == task_map.end())
        continue;

      for (auto* edge : dag_node->getEdges()) {
        const ReactorStructureNode& target = edge->getTargetNode();
        if (!target.is_reaction())
          continue;
        auto tgt_it = task_map.find(&target);
        if (tgt_it == task_map.end())
          continue;
        auto static_schedule_edge =
            static_schedule.makeEdge(*src_it->second, *tgt_it->second, ReactionFiringEdgeType::DATA_DEP);
        static_schedule_edge->set_mlir_type(edge->get_data_type());
      }
    }
  }

  return static_schedule;
}
