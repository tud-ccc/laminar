//
// Created by tanneberger on 7/29/26.
//

#ifndef RFLOW_MLIR_RFLOW_DAG_HPP
#define RFLOW_MLIR_RFLOW_DAG_HPP

#include "rflow-analysis/elements/upstream.hpp"
#include <chrono>
#include <memory>
#include <variant>
#include <vector>
#include <llvm/ADT/DirectedGraph.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/Support/DOTGraphTraits.h>

using ReactorInstance = mlir::rflow::analysis::ReactorInstance;

class StaticScheduleNode;
class StaticScheduleEdge;

enum class StaticScheduleNodeType { TASK = 1, SYNC = 2, DUMMY = 3 };

class StaticScheduleNode : public llvm::DGNode<StaticScheduleNode, StaticScheduleEdge> {
private:
  using SSNodeData = std::variant<std::chrono::nanoseconds, std::pair<mlir::rflow::ReactionOp, ReactorInstance>>;
  StaticScheduleNodeType type_;
  SSNodeData contained_;

public:
  explicit StaticScheduleNode(std::chrono::nanoseconds time)
      : type_(StaticScheduleNodeType::SYNC)
      , contained_(time) {}
  explicit StaticScheduleNode(std::pair<mlir::rflow::ReactionOp, ReactorInstance> reaction)
      : type_(StaticScheduleNodeType::TASK)
      , contained_(std::move(reaction)) {}

  auto get_type() const -> StaticScheduleNodeType { return type_; }
  auto get_time() const -> std::chrono::nanoseconds { return std::get<std::chrono::nanoseconds>(contained_); }
  auto get_reaction() -> std::pair<mlir::rflow::ReactionOp, ReactorInstance>& {
    return std::get<std::pair<mlir::rflow::ReactionOp, ReactorInstance>>(contained_);
  }

  bool isEqualTo(const StaticScheduleNode& N) const {
    // TASK nodes represent individual firings — each object is distinct even
    // if the same reaction fires again at a later logical time step.
    if (type_ == StaticScheduleNodeType::TASK)
      return this == &N;
    return type_ == N.type_ && contained_ == N.contained_;
  }
};

class StaticScheduleEdge : public llvm::DGEdge<StaticScheduleNode, StaticScheduleEdge> {
public:
  explicit StaticScheduleEdge(StaticScheduleNode& target)
      : DGEdge<StaticScheduleNode, StaticScheduleEdge>(target) {}
};

// All make* methods register nodes/edges immediately — callers do not need
// separate addNode() / addEdge() calls.
class StaticSchedule : public llvm::DirectedGraph<StaticScheduleNode, StaticScheduleEdge> {
  std::vector<std::unique_ptr<StaticScheduleNode>> owned_nodes_;
  std::vector<std::unique_ptr<StaticScheduleEdge>> owned_edges_;

public:
  StaticScheduleNode* makeSyncNode(std::chrono::nanoseconds offset) {
    owned_nodes_.push_back(std::make_unique<StaticScheduleNode>(offset));
    auto* node = owned_nodes_.back().get();
    addNode(*node);
    return node;
  }

  StaticScheduleNode* makeTaskNode(std::pair<mlir::rflow::ReactionOp, ReactorInstance> reaction) {
    owned_nodes_.push_back(std::make_unique<StaticScheduleNode>(std::move(reaction)));
    auto* node = owned_nodes_.back().get();
    addNode(*node);
    return node;
  }

  // Creates a directed edge source → target; deduplicates by target pointer.
  StaticScheduleEdge* makeEdge(StaticScheduleNode& source, StaticScheduleNode& target) {
    for (StaticScheduleEdge* e : source.getEdges())
      if (&e->getTargetNode() == &target)
        return e;
    owned_edges_.push_back(std::make_unique<StaticScheduleEdge>(target));
    auto* edge = owned_edges_.back().get();
    source.addEdge(*edge);
    return edge;
  }

  auto generate_dot_file() -> std::string;
  auto emit_qsrir() -> mlir::ModuleOp;
};

// ---------------------------------------------------------------------------
// GraphTraits + DOTGraphTraits — same infrastructure as ReactorDAG / SSFA
// ---------------------------------------------------------------------------

namespace llvm {

template <> struct GraphTraits<StaticScheduleNode*> {
  using NodeRef = StaticScheduleNode*;

  struct EdgeToNode {
    NodeRef operator()(StaticScheduleEdge* E) const { return &E->getTargetNode(); }
  };
  using ChildIteratorType = llvm::mapped_iterator<StaticScheduleNode::iterator, EdgeToNode>;

  static NodeRef getEntryNode(StaticScheduleNode* N) { return N; }
  static ChildIteratorType child_begin(NodeRef N) { return map_iterator(N->begin(), EdgeToNode{}); }
  static ChildIteratorType child_end(NodeRef N) { return map_iterator(N->end(), EdgeToNode{}); }
};

template <> struct GraphTraits<StaticSchedule*> : public GraphTraits<StaticScheduleNode*> {
  using nodes_iterator = llvm::DirectedGraph<StaticScheduleNode, StaticScheduleEdge>::iterator;

  static NodeRef getEntryNode(StaticSchedule* G) { return G->begin() != G->end() ? *G->begin() : nullptr; }
  static nodes_iterator nodes_begin(StaticSchedule* G) { return G->begin(); }
  static nodes_iterator nodes_end(StaticSchedule* G) { return G->end(); }
  static unsigned size(StaticSchedule* G) { return G->size(); }
};

template <> struct DOTGraphTraits<StaticSchedule*> : public DefaultDOTGraphTraits {
  using DefaultDOTGraphTraits::DefaultDOTGraphTraits;

  static std::string getGraphName(const StaticSchedule*) { return "Static Schedule"; }

  static std::string getNodeLabel(StaticScheduleNode* N, StaticSchedule*) {
    if (N->get_type() == StaticScheduleNodeType::SYNC)
      return "SYNC\\nt=" + std::to_string(N->get_time().count()) + "ns";
    auto& [reaction_op, ri] = N->get_reaction();
    std::string label = ri.to_string();
    if (auto sym = reaction_op.getSymName())
      label += sym->str();
    else
      label += "reaction";
    return label;
  }

  static std::string getNodeAttributes(StaticScheduleNode* N, StaticSchedule*) {
    if (N->get_type() == StaticScheduleNodeType::SYNC)
      return "shape=box,style=filled,fillcolor=lightblue";
    return "shape=ellipse";
  }
};

} // namespace llvm

#endif // RFLOW_MLIR_RFLOW_DAG_HPP
