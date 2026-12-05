//
// Created by tanneberger on 7/16/26.
//

#ifndef RFLOW_TO_MLIR_RSG_HPP
#define RFLOW_TO_MLIR_RSG_HPP

#include "ssfa.hpp"
#include "laminar/Analysis/elements/upstream.hpp"

#include <chrono>
#include <variant>
#include <llvm/ADT/DirectedGraph.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/Support/DOTGraphTraits.h>

using ReactorInstance = mlir::rflow::analysis::ReactorInstance;

class ReactorStructureNode;
class ReactorStructureEdge;

enum Phase { STARTUP_PHASE = 0, PERIODIC_PHASE = 1, SHUTDOWN_PHASE = 2 };

class ReactorStructureNode : public llvm::DGNode<ReactorStructureNode, ReactorStructureEdge> {
private:
  using ValueType =
      std::variant<mlir::rflow::ReactionOp, mlir::rflow::TimerOp, mlir::rflow::StartupOp, mlir::rflow::ShutdownOp>;
  ReactorInstance reactor_instance_;
  ValueType contained_;

public:
  template <class T>
  explicit ReactorStructureNode(const ReactorInstance& reactor_instance, const T operation) noexcept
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

  [[nodiscard]] auto isEqualTo(const ReactorStructureNode& N) const -> bool {
    return reactor_instance_ == N.reactor_instance_ && contained_ == N.contained_;
  }
};

class ReactorStructureEdge : public llvm::DGEdge<ReactorStructureNode, ReactorStructureEdge> {
private:
  // logical time delay on that edge
  std::chrono::nanoseconds time_delay_ = std::chrono::nanoseconds::zero();
  // The index of the port the reaction reads from, we need this to correctly generate the containers. This because the
  // if two reactions write to the same output/input port, the last written value wins, hence these two reaction need to
  // write to the same container, then the downstream reaction only reads the single container.
  std::optional<std::size_t> downstream_port_index_ = std::nullopt;
  // The index of the effect in the upstream reaction's effects list that this edge carries.
  // Required to map each outgoing edge to the correct output buffer/flag in code generation.
  std::optional<std::size_t> upstream_port_index_ = std::nullopt;
  // Data-type on this connection
  mlir::Type data_type_;

public:
  explicit ReactorStructureEdge(ReactorStructureNode& TargetNode)
      : DGEdge<ReactorStructureNode, ReactorStructureEdge>(TargetNode) {}
  void set_delay(std::chrono::nanoseconds delay) { time_delay_ = delay; }
  [[nodiscard]] auto get_delay() const noexcept -> std::chrono::nanoseconds { return time_delay_; }

  void set_data_type(mlir::Type data_type) { data_type_ = data_type; }
  [[nodiscard]] auto get_data_type() const -> mlir::Type { return data_type_; }

  void set_downstream_port_index(std::size_t index) { downstream_port_index_ = index; }
  [[nodiscard]] auto get_downstream_port_index() const -> std::optional<std::size_t> { return downstream_port_index_; }

  void set_upstream_port_index(std::size_t index) { upstream_port_index_ = index; }
  [[nodiscard]] auto get_upstream_port_index() const -> std::optional<std::size_t> { return upstream_port_index_; }
};

class ReactorStructureGraph : public llvm::DirectedGraph<ReactorStructureNode, ReactorStructureEdge> {
  std::chrono::nanoseconds duration_startup_ = std::chrono::nanoseconds::zero();
  std::chrono::nanoseconds duration_periodic_phase_ = std::chrono::nanoseconds::zero();
  std::chrono::nanoseconds offset_periodic_phase_ = std::chrono::nanoseconds::zero();

public:
  auto generate_dot_file() -> std::string;
  auto symbolic_execution_internal(Phase exploration_phase) -> SSFA;
  auto symbolic_execution_startup() -> SSFA;
  auto symbolic_execution_periodic() -> SSFA;
  auto symbolic_execution_shutdown() -> SSFA;
};

// ---------------------------------------------------------------------------
// GraphTraits specializations — required by WriteGraph / DOT output
// ---------------------------------------------------------------------------

namespace llvm {

// Specialize for a single node: describes how to reach its children.
// DGNode::begin()/end() yields SSFAEdge* — map each to its target SSFANode*.
template <> struct GraphTraits<ReactorStructureNode*> {
  using NodeRef = ReactorStructureNode*;

  struct EdgeToNode {
    NodeRef operator()(ReactorStructureEdge* E) const { return &E->getTargetNode(); }
  };
  using ChildIteratorType = llvm::mapped_iterator<ReactorStructureNode::iterator, EdgeToNode>;

  static NodeRef getEntryNode(ReactorStructureNode* N) { return N; }
  static ChildIteratorType child_begin(NodeRef N) { return map_iterator(N->begin(), EdgeToNode{}); }
  static ChildIteratorType child_end(NodeRef N) { return map_iterator(N->end(), EdgeToNode{}); }
};

// Specialize for the whole graph: reuse the per-node traversal and add
// graph-level node iteration (DirectedGraph already exposes begin()/end()).
template <> struct GraphTraits<ReactorStructureGraph*> : public GraphTraits<ReactorStructureNode*> {
  using nodes_iterator = llvm::DirectedGraph<ReactorStructureNode, ReactorStructureEdge>::iterator;

  static NodeRef getEntryNode(ReactorStructureGraph* G) { return G->begin() != G->end() ? *G->begin() : nullptr; }
  static nodes_iterator nodes_begin(ReactorStructureGraph* G) { return G->begin(); }
  static nodes_iterator nodes_end(ReactorStructureGraph* G) { return G->end(); }
  static unsigned size(ReactorStructureGraph* G) { return G->size(); }
};

// ---------------------------------------------------------------------------
// DOTGraphTraits specialization — controls visual appearance
// ---------------------------------------------------------------------------

template <> struct DOTGraphTraits<ReactorStructureGraph*> : public DefaultDOTGraphTraits {
  using DefaultDOTGraphTraits::DefaultDOTGraphTraits;

  static std::string getGraphName(const ReactorStructureGraph*) { return "Program DAG"; }

  // Node label: "<instance-path>:<kind>/<sym_name>"
  static std::string getNodeLabel(ReactorStructureNode* N, ReactorStructureGraph*) {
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
  static std::string getEdgeAttributes(ReactorStructureNode* Src,
                                       GraphTraits<ReactorStructureGraph*>::ChildIteratorType EI,
                                       ReactorStructureGraph*) {
    ReactorStructureNode* Target = *EI;
    for (ReactorStructureEdge* E : Src->getEdges()) {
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
    for (const ReactorStructureNode* dag_node : N->getNodes()) {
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

#endif // RFLOW_TO_MLIR_RSG_HPP
