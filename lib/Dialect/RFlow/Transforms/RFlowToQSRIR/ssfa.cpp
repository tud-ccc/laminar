//
// Created by tanneberger on 7/29/26.
//

#include "llvm/Support/GraphWriter.h"
#include "mlir/IR/Diagnostics.h"
#include "rflow-mlir/Dialect/RFlow/Transforms/RFlowToQSRIR/rsg.hpp"
#include "rflow-mlir/Dialect/RFlow/Transforms/RFlowToQSRIR/ssfa.hpp"

#include <algorithm>
#include <queue>
#include <ranges>
#include <unordered_map>
#include <unordered_set>

auto SSFA::generate_dot_file() -> std::string {
  std::string out;
  llvm::raw_string_ostream os(out);
  llvm::WriteGraph(os, this, /*ShortNames=*/false, "SSFA");
  return out;
}

auto SSFA::construct_init_rfg(std::initializer_list<const SSFA*> phases) -> ReactionFiringGraph {
  ReactionFiringGraph rfg;
  // One init node per reactor instance, which allocates its state. An instance
  // can react in startup or shutdown only, so all phases are searched.
  std::vector<ReactorInstance> seen;
  for (const SSFA* phase : phases) {
    for (auto& node : phase->owned_nodes_) {
      for (auto* rsg_node : node->getNodes()) {
        if (!rsg_node->is_reaction())
          continue;
        auto& instance = rsg_node->get_reactor_instance();
        if (std::ranges::find(seen, instance) != seen.end())
          continue;
        seen.push_back(instance);
        rfg.makeInitNode(instance);
      }
    }
  }

  return rfg;
}

auto SSFA::generate_rfg() -> mlir::FailureOr<ReactionFiringGraph> {
  ReactionFiringGraph rfg;

  // Sort by logical time, not by pointer address.
  std::ranges::sort(owned_nodes_, [](const auto& a, const auto& b) { return a->getOffset() < b->getOffset(); });

  // Create N+1 sync nodes — one before and one after each time step — so that
  // every reaction is bounded: sync_t → reaction → sync_{t+1}.
  std::vector<ReactionFiringNode*> sync_nodes;
  std::vector<ReactionFiringNode*> delay_nodes;
  for (const auto& node : owned_nodes_) {
    auto sync_node = rfg.makeSyncNode(node->getOffset());
    sync_node->assign_logical_time(node->getOffset());
    sync_nodes.push_back(sync_node);
  }
  // Trailing fence node after the last time step.
  auto last_offset = hyperperiod_;
  auto sync_node = rfg.makeSyncNode(last_offset);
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
      auto* task = rfg.makeTaskNode({rsg_node->get_value<mlir::rflow::ReactionOp>(), rsg_node->get_reactor_instance()});
      task_maps[idx][rsg_node] = task;
      task->assign_logical_time(leading->get_logical_time());
      rfg.makeEdge(*leading, *task, ReactionFiringEdgeType::SYNC_DEP);
      rfg.makeEdge(*task, *trailing, ReactionFiringEdgeType::SYNC_DEP);
    }

    // Direct edge ensures sync nodes are connected even when no reactions fire.
    auto delay_node = rfg.makeDelayNode(trailing->get_logical_time() - leading->get_logical_time());
    delay_nodes.push_back(delay_node);

    rfg.makeEdge(*leading, *delay_node, ReactionFiringEdgeType::SYNC_DEP);
    rfg.makeEdge(*delay_node, *trailing, ReactionFiringEdgeType::SYNC_DEP);
  }

  // BFS reachability: can we reach `target` from `source` through existing edges?
  // Used to detect cycle-forming ORDERING_DEP edges before adding them.
  auto can_reach = [](ReactionFiringNode* source, ReactionFiringNode* target) -> bool {
    std::unordered_set<ReactionFiringNode*> visited;
    std::queue<ReactionFiringNode*> q;
    q.push(source);
    while (!q.empty()) {
      auto* cur = q.front();
      q.pop();
      if (cur == target)
        return true;
      if (!visited.insert(cur).second)
        continue;
      for (auto* edge : cur->getEdges())
        q.push(&edge->getTargetNode());
    }
    return false;
  };

  // Pass 2: intra-reactor ordering and data dependencies.
  // Also tracks (first_task, last_task) per reactor instance across all timesteps for Pass 3.
  struct LoopBackEntry {
    ReactionFiringNode* first = nullptr;
    ReactionFiringNode* last = nullptr;
  };
  std::vector<std::pair<ReactorInstance, LoopBackEntry>> loop_back_map;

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

    // Data dependencies: copy RSG producer→consumer edges, including cross-step.
    // For each RSG edge, find the nearest consumer firing at or after the current
    // time step (a consumer at a later logical time is still a real data dep).
    // Added BEFORE intra-reactor ordering so cycle detection below is accurate.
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

        auto rfg_edge = rfg.makeEdge(*src_it->second, *tgt_task, ReactionFiringEdgeType::DATA_DEP);
        rfg_edge->set_mlir_type(edge->get_data_type());
        if (auto idx = edge->get_downstream_port_index())
          rfg_edge->set_downstream_port_index(*idx);
        if (auto idx = edge->get_upstream_port_index())
          rfg_edge->set_upstream_port_index(*idx);
      }
    }

    // Intra-reactor ordering: sort by declaration order, chain within timestep, stitch cross-timestep.
    // If chaining would form a cycle with existing DATA_DEP edges the program has a causality loop.
    for (auto& [ri, rsg_nodes] : reactor_groups) {
      std::ranges::stable_sort(rsg_nodes, [](const ReactorStructureNode* a, const ReactorStructureNode* b) {
        auto op_a = a->get_value<mlir::rflow::ReactionOp>();
        auto op_b = b->get_value<mlir::rflow::ReactionOp>();
        return op_a.getOperation()->isBeforeInBlock(op_b.getOperation());
      });
      for (std::size_t j = 0; j + 1 < rsg_nodes.size(); j++) {
        auto* first = task_map.contains(rsg_nodes[j]) ? task_map[rsg_nodes[j]] : nullptr;
        auto* second = task_map.contains(rsg_nodes[j + 1]) ? task_map[rsg_nodes[j + 1]] : nullptr;
        if (first && second) {
          if (can_reach(second, first)) {
            auto& [first_op, first_inst] = first->get_reaction();
            auto& [second_op, second_inst] = second->get_reaction();
            auto diag = first_op.emitError("causality loop detected: reaction '")
                        << first_op.getSymName().value_or("reaction") << "' has priority over '"
                        << second_op.getSymName().value_or("reaction")
                        << "' (declared later in the same reactor), but depends on it "
                           "transitively through inter-reactor connections";
            diag.attachNote(second_op.getLoc()) << "lower-priority reaction that is an upstream data dependency";
            return mlir::failure();
          }
          rfg.makeEdge(*first, *second, ReactionFiringEdgeType::ORDERING_DEP);
        }
      }
      auto* first_task = task_map.contains(rsg_nodes.front()) ? task_map.at(rsg_nodes.front()) : nullptr;
      auto* last_task = task_map.contains(rsg_nodes.back()) ? task_map.at(rsg_nodes.back()) : nullptr;
      if (!first_task || !last_task)
        continue;
      auto it =
          std::find_if(loop_back_map.begin(), loop_back_map.end(), [&ri](const auto& p) { return p.first == ri; });
      if (it == loop_back_map.end())
        loop_back_map.push_back({ri, {first_task, last_task}});
      else {
        // Cross-timestep ordering: previous last_reaction must complete before current first_reaction starts.
        rfg.makeEdge(*it->second.last, *first_task, ReactionFiringEdgeType::ORDERING_DEP);
        it->second.last = last_task;
      }
    }
  }

  // Pass 3: populate loop-back pairs — last_reaction(iter N) must complete before first_reaction(iter N+1).
  for (auto& [ri, ep] : loop_back_map)
    if (ep.first && ep.last && ep.first != ep.last)
      rfg.loop_back_edges_.push_back({ep.last, ep.first});

  return rfg;
}
