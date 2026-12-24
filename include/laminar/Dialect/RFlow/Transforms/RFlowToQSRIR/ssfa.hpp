//
// Created by tanneberger on 7/29/26.
//

#ifndef RFLOW_TO_MLIR_SSFA_HPP
#define RFLOW_TO_MLIR_SSFA_HPP

#include "rfg.hpp"

#include "mlir/Support/LogicalResult.h"

#include <chrono>
#include <memory>
#include <vector>
#include <llvm/ADT/DirectedGraph.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/Support/DOTGraphTraits.h>

// Full definition lives in reactor_dag.hpp — only pointers stored here.
class ReactorStructureNode;

class SSFANode;
class SSFAEdge;

class SSFANode : public llvm::DGNode<SSFANode, SSFAEdge> {
private:
  using Nodes = std::vector<const ReactorStructureNode*>;
  Nodes nodes_;
  std::chrono::nanoseconds offset_ = std::chrono::nanoseconds::zero();

public:
  explicit SSFANode(const Nodes& nodes, std::chrono::nanoseconds offset) noexcept
      : nodes_(nodes)
      , offset_(offset) {}

  Nodes& getNodes() { return nodes_; }
  std::chrono::nanoseconds getOffset() const { return offset_; }

  bool isEqualTo(const SSFANode& N) const { return nodes_ == N.nodes_; }
};

class SSFAEdge : public llvm::DGEdge<SSFANode, SSFAEdge> {
private:
  std::chrono::nanoseconds time_delta_ = std::chrono::nanoseconds::zero();

public:
  explicit SSFAEdge(SSFANode& target, std::chrono::nanoseconds delta = std::chrono::nanoseconds::zero())
      : DGEdge<SSFANode, SSFAEdge>(target)
      , time_delta_(delta) {}

  auto get_delta() const noexcept -> std::chrono::nanoseconds { return time_delta_; }
};

// SSFA owns its nodes and edges via unique_ptr so they stay alive across moves.
class SSFA : public llvm::DirectedGraph<SSFANode, SSFAEdge> {
  std::vector<std::unique_ptr<SSFANode>> owned_nodes_;
  std::vector<std::unique_ptr<SSFAEdge>> owned_edges_;
  std::chrono::nanoseconds hyperperiod_ = std::chrono::nanoseconds::zero();

public:
  void set_hyperperiod(std::chrono::nanoseconds hyperperiod) { hyperperiod_ = hyperperiod; }
  auto get_hyperperiod() -> std::chrono::nanoseconds { return hyperperiod_; }

  SSFANode* makeNode(std::vector<const ReactorStructureNode*> nodes, std::chrono::nanoseconds offset) {
    owned_nodes_.push_back(std::make_unique<SSFANode>(nodes, offset));
    return owned_nodes_.back().get();
  }

  SSFAEdge* makeEdge(SSFANode& target, std::chrono::nanoseconds delta) {
    owned_edges_.push_back(std::make_unique<SSFAEdge>(target, delta));
    return owned_edges_.back().get();
  }

  auto generate_dot_file() -> std::string;
  auto generate_rfg() -> mlir::FailureOr<ReactionFiringGraph>;
  // One init node per reactor instance with a reaction in any of the given phases.
  static auto construct_init_rfg(std::initializer_list<const SSFA*> phases) -> ReactionFiringGraph;
};

// ---------------------------------------------------------------------------
// GraphTraits specializations for SSFA — structural adapter for WriteGraph.
// DOTGraphTraits<SSFA*> lives in reactor_dag.hpp (needs ReactorDAGNode methods).
// ---------------------------------------------------------------------------

namespace llvm {

template <> struct GraphTraits<SSFANode*> {
  using NodeRef = SSFANode*;

  struct EdgeToNode {
    NodeRef operator()(SSFAEdge* E) const { return &E->getTargetNode(); }
  };
  using ChildIteratorType = llvm::mapped_iterator<SSFANode::iterator, EdgeToNode>;

  static NodeRef getEntryNode(SSFANode* N) { return N; }
  static ChildIteratorType child_begin(NodeRef N) { return map_iterator(N->begin(), EdgeToNode{}); }
  static ChildIteratorType child_end(NodeRef N) { return map_iterator(N->end(), EdgeToNode{}); }
};

template <> struct GraphTraits<SSFA*> : public GraphTraits<SSFANode*> {
  using nodes_iterator = llvm::DirectedGraph<SSFANode, SSFAEdge>::iterator;

  static NodeRef getEntryNode(SSFA* G) { return G->begin() != G->end() ? *G->begin() : nullptr; }
  static nodes_iterator nodes_begin(SSFA* G) { return G->begin(); }
  static nodes_iterator nodes_end(SSFA* G) { return G->end(); }
  static unsigned size(SSFA* G) { return G->size(); }
};

} // namespace llvm

#endif // RFLOW_TO_MLIR_SSFA_HPP
