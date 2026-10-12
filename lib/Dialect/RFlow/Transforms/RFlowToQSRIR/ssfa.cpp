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

auto SSFA::generate_init_schedule() -> ReactionFiringGraph {
  ReactionFiringGraph static_schedule;
  // here we add init nodes for initializing the reactor state in the future inside these nodes the constructor is also
  // called
  for (auto& node : owned_nodes_) {
    for (auto rsg_node : node->getNodes()) {
      if (!rsg_node->is_reaction())
        continue;
      auto& instance = rsg_node->get_reactor_instance();
      static_schedule.makeInitNode(instance);
    }
  }

  return static_schedule;
}

auto SSFA::generate_static_schedule() -> ReactionFiringGraph {
  ReactionFiringGraph static_schedule;

  // Sort by logical time, not by pointer address.
  std::ranges::sort(owned_nodes_, [](const auto& a, const auto& b) { return a->getOffset() < b->getOffset(); });

  // Create N+1 sync nodes — one before and one after each time step — so that
  // every reaction is bounded: sync_t → reaction → sync_{t+1}.
  std::vector<ReactionFiringNode*> sync_nodes;
  std::vector<ReactionFiringNode*> delay_nodes;
  for (const auto& node : owned_nodes_) {
    auto sync_node = static_schedule.makeSyncNode(node->getOffset());
    sync_node->assign_logical_time(node->getOffset());
    sync_nodes.push_back(sync_node);
  }
  // Trailing fence node after the last time step.
  auto last_offset = hyperperiod_;
  auto sync_node = static_schedule.makeSyncNode(last_offset);
  sync_node->assign_logical_time(last_offset);
  sync_nodes.push_back(sync_node);

  // Per-time-step map: ReactorStructureNode* → ReactionFiringNode* node for that firing.
  using TaskMap = std::unordered_map<const ReactorStructureNode*, ReactionFiringNode*>;
  std::vector<TaskMap> task_maps(owned_nodes_.size());

  // Pass 1: add sync-to-sync edges, release and termination edges
  for (std::size_t idx = 0; idx < owned_nodes_.size(); idx++) {
    auto* leading = sync_nodes[idx];
    auto* trailing = sync_nodes[idx + 1];

    for (const ReactorStructureNode* rsg_node : owned_nodes_[idx]->getNodes()) {
      if (!rsg_node->is_reaction())
        continue;
      auto* task = static_schedule.makeTaskNode(
          {rsg_node->get_value<mlir::rflow::ReactionOp>(), rsg_node->get_reactor_instance()});
      task_maps[idx][rsg_node] = task;
      task->assign_logical_time(leading->get_logical_time());
      static_schedule.makeEdge(*leading, *task, ReactionFiringEdgeType::SYNC_DEP);
      static_schedule.makeEdge(*task, *trailing, ReactionFiringEdgeType::SYNC_DEP);
    }

    // Direct edge ensures sync nodes are connected even when no reactions fire.
    auto delay_node = static_schedule.makeDelayNode(trailing->get_logical_time() - leading->get_logical_time());
    delay_nodes.push_back(delay_node);

    static_schedule.makeEdge(*leading, *delay_node, ReactionFiringEdgeType::SYNC_DEP);
    static_schedule.makeEdge(*delay_node, *trailing, ReactionFiringEdgeType::SYNC_DEP);
  }

  // Pass 2: intra-reactor ordering and data dependencies.
  for (std::size_t idx = 0; idx < owned_nodes_.size(); idx++) {
    auto& task_map = task_maps[idx];

    // Group reaction rsg_nodes by reactor instance (linear search — small N).
    using Group = std::pair<ReactorInstance, std::vector<const ReactorStructureNode*>>;
    std::vector<Group> reactor_groups;
    for (const ReactorStructureNode* rsg_node : owned_nodes_[idx]->getNodes()) {
      if (!rsg_node->is_reaction()) {
        continue;
      }
      const auto& ri = rsg_node->get_reactor_instance();
      auto it =
          std::find_if(reactor_groups.begin(), reactor_groups.end(), [&ri](const Group& g) { return g.first == ri; });
      if (it == reactor_groups.end())
        reactor_groups.push_back({ri, {rsg_node}});
      else
        it->second.push_back(rsg_node);
    }

    // Intra-reactor ordering: sort by body-declaration order, then chain.
    for (auto& rsg_nodes : reactor_groups | std::views::values) {
      if (rsg_nodes.size() < 2)
        continue;
      std::ranges::stable_sort(rsg_nodes, [](const ReactorStructureNode* a, const ReactorStructureNode* b) {
        auto op_a = a->get_value<mlir::rflow::ReactionOp>();
        auto op_b = b->get_value<mlir::rflow::ReactionOp>();
        return op_a.getOperation()->isBeforeInBlock(op_b.getOperation());
      });
      for (std::size_t j = 0; j + 1 < rsg_nodes.size(); j++) {
        auto* first = task_map.contains(rsg_nodes[j]) ? task_map[rsg_nodes[j]] : nullptr;
        auto* second = task_map.contains(rsg_nodes[j + 1]) ? task_map[rsg_nodes[j + 1]] : nullptr;
        if (first && second) {
          static_schedule.makeEdge(*first, *second, ReactionFiringEdgeType::ORDERING_DEP);
        }
      }
    }

    // Data dependencies: copy RSG producer→consumer edges, including cross-step.
    // For each RSG edge, find the nearest consumer firing at or after the current
    // time step (a consumer at a later logical time is still a real data dep).
    for (const ReactorStructureNode* rsg_node : owned_nodes_[idx]->getNodes()) {
      if (!rsg_node->is_reaction())
        continue;
      auto src_it = task_map.find(rsg_node);
      if (src_it == task_map.end())
        continue;

      for (auto* edge : rsg_node->getEdges()) {
        const ReactorStructureNode& target = edge->getTargetNode();
        if (!target.is_reaction()) {
          continue;
        }

        ReactionFiringNode* tgt_task = nullptr;
        for (std::size_t search_idx = idx; search_idx < task_maps.size(); ++search_idx) {
          auto it = task_maps[search_idx].find(&target);
          if (it != task_maps[search_idx].end()) {
            tgt_task = it->second;
            break;
          }
        }
        if (!tgt_task) {
          continue;
        }

        auto static_schedule_edge =
            static_schedule.makeEdge(*src_it->second, *tgt_task, ReactionFiringEdgeType::DATA_DEP);
        static_schedule_edge->set_mlir_type(edge->get_data_type());
      }
    }
  }

  return static_schedule;
}
