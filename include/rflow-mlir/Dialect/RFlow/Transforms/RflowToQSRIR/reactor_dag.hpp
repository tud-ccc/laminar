//
// Created by tanneberger on 7/16/26.
//

#ifndef RFLOW_MLIR_REACTOR_DAG_HPP
#define RFLOW_MLIR_REACTOR_DAG_HPP

#include "ssfa.hpp"
#include "rflow-analysis/elements/upstream.hpp"

#include <chrono>
#include <variant>
#include <llvm/ADT/DirectedGraph.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/Support/DOTGraphTraits.h>

using ReactorInstance = mlir::rflow::analysis::ReactorInstance;

class ReactorDAGNode;
class ReactorDAGEdge;

class ReactorDAGNode : public llvm::DGNode<ReactorDAGNode, ReactorDAGEdge> {
private:
  using ValueType =
      std::variant<mlir::rflow::ReactionOp, mlir::rflow::TimerOp, mlir::rflow::StartupOp, mlir::rflow::ShutdownOp>;
  ReactorInstance reactor_instance_;
  ValueType contained_;

public:
  template <class T>
  explicit ReactorDAGNode(const ReactorInstance& reactor_instance, const T operation) noexcept
      : reactor_instance_(reactor_instance)
      , contained_(operation) {
    assert((std::is_same_v<T, mlir::rflow::ReactionOp> || std::is_same_v<T, mlir::rflow::TimerOp> ||
            std::is_same_v<T, mlir::rflow::StartupOp> || std::is_same_v<T, mlir::rflow::ShutdownOp>));
  };

  auto is_reaction() const noexcept -> bool { return contained_.index() == 0; }
  auto is_timer() const noexcept -> bool { return contained_.index() == 1; }
  auto is_startup() const noexcept -> bool { return contained_.index() == 2; }
  auto is_shutdown() const noexcept -> bool { return contained_.index() == 3; }
  auto get_reactor_instance() const noexcept -> const ReactorInstance& { return reactor_instance_; }
  template <class T> auto get_value() const noexcept -> const T& {
    assert((std::is_same_v<T, mlir::rflow::ReactionOp> || std::is_same_v<T, mlir::rflow::TimerOp> ||
            std::is_same_v<T, mlir::rflow::StartupOp> || std::is_same_v<T, mlir::rflow::ShutdownOp>));
    return std::get<T>(contained_);
  }

  bool isEqualTo(const ReactorDAGNode& N) const {
    return reactor_instance_ == N.reactor_instance_ && contained_ == N.contained_;
  }
};

class ReactorDAGEdge : public llvm::DGEdge<ReactorDAGNode, ReactorDAGEdge> {
private:
  std::chrono::nanoseconds time_delay_ = std::chrono::nanoseconds::zero();
  mlir::Type data_type_;

public:
  explicit ReactorDAGEdge(ReactorDAGNode& TargetNode)
      : DGEdge<ReactorDAGNode, ReactorDAGEdge>(TargetNode) {}
  void set_delay(std::chrono::nanoseconds delay) { time_delay_ = delay; }
  auto get_delay() const noexcept -> std::chrono::nanoseconds { return time_delay_; }

  void set_data_type(mlir::Type data_type) { data_type_ = data_type; }
  auto get_data_type() -> mlir::Type { return data_type_; }
};

class ReactorDAG : public llvm::DirectedGraph<ReactorDAGNode, ReactorDAGEdge> {
public:
  auto generate_dot_file() -> std::string;
  auto simulate() -> SSFA;
};

// ---------------------------------------------------------------------------
// GraphTraits specializations — required by WriteGraph / DOT output
// ---------------------------------------------------------------------------

namespace llvm {

// Specialize for a single node: describes how to reach its children.
// DGNode::begin()/end() yields SSFAEdge* — map each to its target SSFANode*.
template <> struct GraphTraits<ReactorDAGNode*> {
  using NodeRef = ReactorDAGNode*;

  struct EdgeToNode {
    NodeRef operator()(ReactorDAGEdge* E) const { return &E->getTargetNode(); }
  };
  using ChildIteratorType = llvm::mapped_iterator<ReactorDAGNode::iterator, EdgeToNode>;

  static NodeRef getEntryNode(ReactorDAGNode* N) { return N; }
  static ChildIteratorType child_begin(NodeRef N) { return map_iterator(N->begin(), EdgeToNode{}); }
  static ChildIteratorType child_end(NodeRef N) { return map_iterator(N->end(), EdgeToNode{}); }
};

// Specialize for the whole graph: reuse the per-node traversal and add
// graph-level node iteration (DirectedGraph already exposes begin()/end()).
template <> struct GraphTraits<ReactorDAG*> : public GraphTraits<ReactorDAGNode*> {
  using nodes_iterator = llvm::DirectedGraph<ReactorDAGNode, ReactorDAGEdge>::iterator;

  static NodeRef getEntryNode(ReactorDAG* G) { return G->begin() != G->end() ? *G->begin() : nullptr; }
  static nodes_iterator nodes_begin(ReactorDAG* G) { return G->begin(); }
  static nodes_iterator nodes_end(ReactorDAG* G) { return G->end(); }
  static unsigned size(ReactorDAG* G) { return G->size(); }
};

// ---------------------------------------------------------------------------
// DOTGraphTraits specialization — controls visual appearance
// ---------------------------------------------------------------------------

template <> struct DOTGraphTraits<ReactorDAG*> : public DefaultDOTGraphTraits {
  using DefaultDOTGraphTraits::DefaultDOTGraphTraits;

  static std::string getGraphName(const ReactorDAG*) { return "Program DAG"; }

  // Node label: "<instance-path>:<kind>/<sym_name>"
  static std::string getNodeLabel(ReactorDAGNode* N, ReactorDAG*) {
    std::string label = N->get_reactor_instance().to_string();
    if (N->is_reaction()) {
      auto op = N->get_value<mlir::rflow::ReactionOp>();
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
  static std::string getEdgeAttributes(ReactorDAGNode* Src, GraphTraits<ReactorDAG*>::ChildIteratorType EI,
                                       ReactorDAG*) {
    ReactorDAGNode* Target = *EI;
    for (ReactorDAGEdge* E : Src->getEdges()) {
      if (&E->getTargetNode() == Target && E->get_delay().count() != 0) {
        return "label=\"" + std::to_string(E->get_delay().count()) + "ns\"";
      }
    }
    return "";
  }
};

// ---------------------------------------------------------------------------
// DOTGraphTraits for SSFA — lives here because node labels need ReactorDAGNode.
// GraphTraits<SSFANode*> / GraphTraits<SSFA*> are in ssfa.hpp.
// ---------------------------------------------------------------------------

template <> struct DOTGraphTraits<SSFA*> : public DefaultDOTGraphTraits {
  using DefaultDOTGraphTraits::DefaultDOTGraphTraits;

  static std::string getGraphName(const SSFA*) { return "SSFA"; }

  static std::string getNodeLabel(SSFANode* N, SSFA*) {
    std::string label = "t=" + std::to_string(N->getOffset().count()) + "ns\\n";
    for (const ReactorDAGNode* dag_node : N->getNodes()) {
      label += dag_node->get_reactor_instance().to_string();
      if (dag_node->is_reaction()) {
        auto op = dag_node->get_value<mlir::rflow::ReactionOp>();
        label += op.getSymName() ? op.getSymName()->str() : "reaction";
      } else if (dag_node->is_timer()) {
        label += "timer";
      } else if (dag_node->is_startup()) {
        label += "startup";
      } else if (dag_node->is_shutdown()) {
        label += "shutdown";
      }
      label += "\\n";
    }
    return label;
  }

  static std::string getEdgeAttributes(SSFANode* Src, GraphTraits<SSFA*>::ChildIteratorType EI, SSFA*) {
    SSFANode* Target = *EI;
    for (SSFAEdge* E : Src->getEdges()) {
      if (&E->getTargetNode() == Target)
        return "label=\"+" + std::to_string(E->get_delta().count()) + "ns\"";
    }
    return "";
  }
};

} // namespace llvm

#endif // RFLOW_MLIR_REACTOR_DAG_HPP
