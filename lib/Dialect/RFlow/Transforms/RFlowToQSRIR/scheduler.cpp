//
// Created by tanneberger on 11/20/26.
//

#include "rflow-mlir/Dialect/RFlow/Transforms/RFlowToQSRIR/scheduler.hpp"

void GreedyScheduler::schedule_rfg(ReactionFiringGraph& graph) const {
  assert(num_cores_ > 0);
  std::size_t current_core = 0;
  for (auto node : graph) {
    if (node->get_core() == -1) {
      current_core = (current_core + 1) % num_cores_;
      if (node->get_type() == RFGNodeType::FIRING) {
        node->assign_core(current_core);
      } else if (node->get_type() == RFGNodeType::INIT) {
        node->assign_core(0);
      }
    }
  }
}

void LoadFillingScheduler::schedule_rfg(ReactionFiringGraph& graph) const {
  assert(max_cores_ > 0);
  // Count FIRING nodes to derive a per-core capacity ceiling.
  std::size_t total_firing = 0;
  for (auto* node : graph)
    if (node->get_type() == RFGNodeType::FIRING)
      ++total_firing;

  // Ceiling division: last core may carry fewer reactions than the others.
  const std::size_t capacity = (total_firing + max_cores_ - 1) / max_cores_;
  std::vector<std::size_t> core_load(max_cores_, 0);

  // Kahn BFS: process nodes in topological order so every upstream is already
  // assigned before we pick a core for the current node.
  std::unordered_map<ReactionFiringNode*, int> in_degree;
  for (auto* node : graph)
    in_degree[node] = 0;
  for (auto* node : graph)
    for (auto* edge : node->getEdges())
      ++in_degree[&edge->getTargetNode()];

  std::deque<ReactionFiringNode*> ready;
  for (auto& [node, deg] : in_degree)
    if (deg == 0)
      ready.push_back(node);

  while (!ready.empty()) {
    auto* node = ready.front();
    ready.pop_front();
    for (auto* edge : node->getEdges())
      if (--in_degree[&edge->getTargetNode()] == 0)
        ready.push_back(&edge->getTargetNode());

    if (node->get_type() == RFGNodeType::INIT) {
      node->assign_core(0);
      continue;
    }
    if (node->get_type() != RFGNodeType::FIRING)
      continue;

    // Count already-assigned FIRING upstreams per core (affinity).
    std::vector<std::size_t> affinity(max_cores_, 0);
    for (auto* up : node->get_upstreams())
      if (up->get_type() == RFGNodeType::FIRING && up->get_core() >= 0)
        ++affinity[up->get_core()];

    // Sibling avoidance: for fan-out patterns (multiple reactions sharing the same
    // upstream), zero the affinity bonus for cores that already hold a sibling so
    // that independent parallel workers spread across cores via load-balancing.
    for (auto* up : node->get_upstreams()) {
      if (up->get_type() != RFGNodeType::FIRING || up->get_core() < 0)
        continue;
      for (auto* edge : up->getEdges()) {
        auto* sib = &edge->getTargetNode();
        if (sib == node || sib->get_type() != RFGNodeType::FIRING || sib->get_core() < 0)
          continue;
        affinity[sib->get_core()] = 0;
      }
    }

    // Primary key: highest upstream affinity (fewest new cross-core sync edges).
    // Tie-break: lowest existing load (spread independent reactions across cores
    // to maximise parallelism within a logical timestep).
    std::size_t best = 0;
    for (std::size_t c = 1; c < max_cores_; ++c) {
      if (affinity[c] > affinity[best] || (affinity[c] == affinity[best] && core_load[c] < core_load[best]))
        best = c;
    }

    // If the chosen core is full, spill to the least-loaded core that still has room.
    // (Least-loaded matches the primary tie-break and spreads parallel reactions.)
    if (core_load[best] >= capacity) {
      std::size_t min_load = capacity;
      for (std::size_t c = 0; c < max_cores_; ++c) {
        if (core_load[c] < min_load) {
          min_load = core_load[c];
          best = c;
        }
      }
    }

    node->assign_core(static_cast<int>(best));
    ++core_load[best];
  }
}
