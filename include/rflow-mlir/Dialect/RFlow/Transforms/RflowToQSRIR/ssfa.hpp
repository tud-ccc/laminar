//
// Created by tanneberger on 7/16/26.
//

#ifndef RFLOW_MLIR_SSFA_HPP
#define RFLOW_MLIR_SSFA_HPP

#include "rflow-analysis/elements/upstream.hpp"
#include "rflow-mlir/Target/ReactorUC/elements/reaction.hpp"

#include <chrono>
#include <variant>
#include <llvm/ADT/DirectedGraph.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/Support/DOTGraphTraits.h>

using ReactorInstance = mlir::rflow::analysis::ReactorInstance;

class SSFANode;
class SSFAEdge;

class SSFANode : public llvm::DGNode<SSFANode, SSFAEdge> {
private:
  using ValueType =
      std::variant<mlir::rflow::ReactionOp, mlir::rflow::TimerOp, mlir::rflow::StartupOp, mlir::rflow::ShutdownOp>;
  ReactorInstance reactor_instance_;
  ValueType contained_;

public:
  explicit SSFANode(const ReactorInstance& reactor_instance, const mlir::rflow::ReactionOp reaction_op) noexcept
      : reactor_instance_(reactor_instance)
      , contained_(reaction_op) {};

  explicit SSFANode(const ReactorInstance& reactor_instance, const mlir::rflow::TimerOp timer_op) noexcept
      : reactor_instance_(reactor_instance)
      , contained_(timer_op) {};

  explicit SSFANode(const ReactorInstance& reactor_instance, const mlir::rflow::StartupOp startup_op) noexcept
      : reactor_instance_(reactor_instance)
      , contained_(startup_op) {};

  explicit SSFANode(const ReactorInstance& reactor_instance, const mlir::rflow::ShutdownOp shutdown_op) noexcept
      : reactor_instance_(reactor_instance)
      , contained_(shutdown_op) {};

  auto is_reaction() const noexcept -> bool { return contained_.index() == 0; }
  auto is_timer() const noexcept -> bool { return contained_.index() == 1; }
  auto is_startup() const noexcept -> bool { return contained_.index() == 2; }
  auto is_shutdown() const noexcept -> bool { return contained_.index() == 3; }
  auto get_reactor_instance() const noexcept -> const ReactorInstance& { return reactor_instance_; }
  auto get_value() const noexcept -> const ValueType& { return contained_; }

  bool isEqualTo(const SSFANode& N) const {
    return reactor_instance_ == N.reactor_instance_ && contained_ == N.contained_;
  }
};

class SSFAEdge : public llvm::DGEdge<SSFANode, SSFAEdge> {
private:
  std::chrono::nanoseconds time_delay_ = std::chrono::nanoseconds::zero();

public:
  explicit SSFAEdge(SSFANode& TargetNode)
      : DGEdge<SSFANode, SSFAEdge>(TargetNode) {}
  void set_delay(std::chrono::nanoseconds delay) { time_delay_ = delay; }
  auto get_delay() const noexcept -> std::chrono::nanoseconds { return time_delay_; }
};

class ProgramDAG : public llvm::DirectedGraph<SSFANode, SSFAEdge> {
public:
  auto generate_dot_file() -> std::string;
};

class StateSpaceFiniteAutomata {
public:
  StateSpaceFiniteAutomata() noexcept = default;
};

// ---------------------------------------------------------------------------
// GraphTraits specializations — required by WriteGraph / DOT output
// ---------------------------------------------------------------------------

namespace llvm {

// Specialize for a single node: describes how to reach its children.
// DGNode::begin()/end() yields SSFAEdge* — map each to its target SSFANode*.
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

// Specialize for the whole graph: reuse the per-node traversal and add
// graph-level node iteration (DirectedGraph already exposes begin()/end()).
template <> struct GraphTraits<ProgramDAG*> : public GraphTraits<SSFANode*> {
  using nodes_iterator = llvm::DirectedGraph<SSFANode, SSFAEdge>::iterator;

  static NodeRef getEntryNode(ProgramDAG* G) { return G->begin() != G->end() ? *G->begin() : nullptr; }
  static nodes_iterator nodes_begin(ProgramDAG* G) { return G->begin(); }
  static nodes_iterator nodes_end(ProgramDAG* G) { return G->end(); }
  static unsigned size(ProgramDAG* G) { return G->size(); }
};

// ---------------------------------------------------------------------------
// DOTGraphTraits specialization — controls visual appearance
// ---------------------------------------------------------------------------

template <> struct DOTGraphTraits<ProgramDAG*> : public DefaultDOTGraphTraits {
  using DefaultDOTGraphTraits::DefaultDOTGraphTraits;

  static std::string getGraphName(const ProgramDAG*) { return "Program DAG"; }

  // Node label: "<instance-path>:<kind>/<sym_name>"
  static std::string getNodeLabel(SSFANode* N, ProgramDAG*) {
    std::string label = N->get_reactor_instance().to_string();
    if (N->is_reaction()) {
      auto op = std::get<mlir::rflow::ReactionOp>(N->get_value());
      if (auto sym = op.getSymName())
        label += sym->str();
      else
        label += "reaction";
    } else if (N->is_timer()) {
      label += "timer";
    } else if (N->is_startup()) {
      label += "startup";
    } else if (N->is_shutdown()) {
      label += "shutdown";
    }
    return label;
  }

  // Edge label: show delay in nanoseconds when non-zero.
  // EI is the child (node) iterator; walk the source node's edge list to find
  // the matching edge so we can read its delay.
  static std::string getEdgeAttributes(SSFANode* Src, GraphTraits<ProgramDAG*>::ChildIteratorType EI, ProgramDAG*) {
    SSFANode* Target = *EI;
    for (SSFAEdge* E : Src->getEdges()) {
      if (&E->getTargetNode() == Target && E->get_delay().count() != 0) {
        return "label=\"" + std::to_string(E->get_delay().count()) + "ns\"";
      }
    }
    return "";
  }
};

} // namespace llvm

#endif // RFLOW_MLIR_SSFA_HPP
