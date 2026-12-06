//
// Created by tanneberger on 11/20/26.
//

#include "laminar/Dialect/RFlow/Transforms/RFlowToQSRIR/scheduler.hpp"
#include "llvm/Support/ErrorHandling.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/JSON.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/Program.h"
#include "llvm/Support/raw_ostream.h"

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

// ---------------------------------------------------------------------------
// RFGScheduler default schedule_all — calls schedule_rfg per phase
// ---------------------------------------------------------------------------

auto RFGScheduler::schedule_all(ReactionFiringGraph& init, ReactionFiringGraph& startup, ReactionFiringGraph& periodic,
                                ReactionFiringGraph& shutdown, std::chrono::nanoseconds) -> bool {
  schedule_rfg(init);
  schedule_rfg(startup);
  schedule_rfg(periodic);
  schedule_rfg(shutdown);
  return true;
}

// ---------------------------------------------------------------------------
// ExternalScheduler
// ---------------------------------------------------------------------------

static auto serialize_phase(ReactionFiringGraph& rfg, std::chrono::nanoseconds period_ns = {}) -> llvm::json::Object {
  std::unordered_map<ReactionFiringNode*, size_t> idx;
  for (size_t i = 0; i < rfg.owned_nodes_.size(); ++i)
    idx[rfg.owned_nodes_[i].get()] = i;

  llvm::json::Array nodes;
  for (size_t i = 0; i < rfg.owned_nodes_.size(); ++i) {
    auto* n = rfg.owned_nodes_[i].get();
    llvm::json::Object node;
    node["id"] = static_cast<int64_t>(i);
    node["logical_time_ns"] = n->get_logical_time().count();
    switch (n->get_type()) {
    case RFGNodeType::FIRING: {
      auto& [reaction_op, ri] = n->get_reaction();
      node["type"] = "FIRING";
      node["reaction"] = "Reactor_" + ri.current_reactor().getSymName().str() + "_" + reaction_op.getSymName()->str();
      node["reactor"] = ri.to_string();
      break;
    }
    case RFGNodeType::SYNC:
      node["type"] = "SYNC";
      node["time_ns"] = n->get_time().count();
      break;
    case RFGNodeType::DELAY:
      node["type"] = "DELAY";
      node["time_ns"] = n->get_time().count();
      break;
    case RFGNodeType::INIT:
      node["type"] = "INIT";
      node["reactor"] = n->get_reactor_instance().to_string();
      break;
    }
    nodes.push_back(std::move(node));
  }

  llvm::json::Array edges;
  for (const auto& e : rfg.owned_edges_) {
    llvm::json::Object edge;
    edge["from"] = static_cast<int64_t>(idx[e->get_source()]);
    edge["to"] = static_cast<int64_t>(idx[&e->getTargetNode()]);
    switch (e->get_type()) {
    case ReactionFiringEdgeType::DATA_DEP:
      edge["type"] = "DATA_DEP";
      break;
    case ReactionFiringEdgeType::ORDERING_DEP:
      edge["type"] = "ORDERING_DEP";
      break;
    case ReactionFiringEdgeType::SYNC_DEP:
      edge["type"] = "SYNC_DEP";
      break;
    }
    if (auto up = e->get_upstream_port_index())
      edge["upstream_port"] = static_cast<int64_t>(*up);
    if (auto dn = e->get_downstream_port_index())
      edge["downstream_port"] = static_cast<int64_t>(*dn);
    edges.push_back(std::move(edge));
  }

  llvm::json::Object phase;
  phase["nodes"] = std::move(nodes);
  phase["edges"] = std::move(edges);
  if (period_ns.count())
    phase["period_ns"] = period_ns.count();
  if (!rfg.loop_back_edges_.empty()) {
    llvm::json::Array loop_backs;
    for (auto& [from, to] : rfg.loop_back_edges_) {
      llvm::json::Object lb;
      lb["from"] = static_cast<int64_t>(idx.at(from));
      lb["to"] = static_cast<int64_t>(idx.at(to));
      loop_backs.push_back(std::move(lb));
    }
    phase["loop_back_edges"] = std::move(loop_backs);
  }
  return phase;
}

static void apply_phase(ReactionFiringGraph& rfg, const llvm::json::Object* obj) {
  if (!obj)
    return;
  for (const auto& [key, val] : *obj) {
    uint64_t id;
    if (llvm::StringRef(key).getAsInteger(10, id))
      continue;
    if (id >= rfg.owned_nodes_.size())
      continue;
    if (auto core = val.getAsInteger())
      rfg.owned_nodes_[id]->assign_core(static_cast<int>(*core));
  }
}

void ExternalScheduler::schedule_rfg(ReactionFiringGraph&) const {
  llvm_unreachable("ExternalScheduler: use schedule_all");
}

auto ExternalScheduler::schedule_all(ReactionFiringGraph& init, ReactionFiringGraph& startup,
                                     ReactionFiringGraph& periodic, ReactionFiringGraph& shutdown,
                                     std::chrono::nanoseconds period_ns) -> bool {
  llvm::json::Object phases;
  phases["init"] = serialize_phase(init);
  phases["startup"] = serialize_phase(startup);
  phases["periodic"] = serialize_phase(periodic, period_ns);
  phases["shutdown"] = serialize_phase(shutdown);

  llvm::json::Object root;
  root["num_cores"] = static_cast<int64_t>(num_cores_);
  root["phases"] = std::move(phases);

  int in_fd;
  llvm::SmallString<128> in_path;
  if (llvm::sys::fs::createTemporaryFile("rfg_in", "json", in_fd, in_path)) {
    llvm::errs() << "external scheduler: failed to create input temp file\n";
    return false;
  }
  {
    llvm::raw_fd_ostream in_stream(in_fd, /*shouldClose=*/true);
    in_stream << llvm::json::Value(std::move(root));
  }

  llvm::SmallString<128> out_path = in_path;
  out_path += ".out";

  // Invoke external scheduler: <path> <input.json> <output.json>
  llvm::StringRef argv[] = {path_, llvm::StringRef(in_path), llvm::StringRef(out_path)};
  std::string err_msg;
  bool exec_failed = false;
  int rc = llvm::sys::ExecuteAndWait(path_, argv, /*Env=*/std::nullopt, /*Redirects=*/{},
                                     /*SecondsToWait=*/0, /*MemoryLimit=*/0, &err_msg, &exec_failed);
  if (exec_failed || rc != 0) {
    llvm::errs() << "external scheduler failed (exit=" << rc << "): " << err_msg << "\n";
    return false;
  }

  // Read and apply assignments
  auto buf = llvm::MemoryBuffer::getFile(out_path);
  if (!buf) {
    llvm::errs() << "external scheduler: failed to read output file\n";
    return false;
  }
  auto parsed = llvm::json::parse((*buf)->getBuffer());
  if (!parsed) {
    llvm::errs() << "external scheduler: invalid JSON in output\n";
    return false;
  }
  auto* result_obj = parsed->getAsObject();
  auto* assignments = result_obj ? result_obj->getObject("assignments") : nullptr;
  if (!assignments) {
    llvm::errs() << "external scheduler: missing 'assignments' in output\n";
    return false;
  }

  apply_phase(init, assignments->getObject("init"));
  apply_phase(startup, assignments->getObject("startup"));
  apply_phase(periodic, assignments->getObject("periodic"));
  apply_phase(shutdown, assignments->getObject("shutdown"));
  return true;
}
