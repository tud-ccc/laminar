//
// Created by tanneberger on 7/29/26.
//

#ifndef RFLOW_TO_MLIR_RFG_HPP
#define RFLOW_TO_MLIR_RFG_HPP

#include "laminar/Analysis/elements/upstream.hpp"
#include <chrono>
#include <deque>
#include <memory>
#include <unordered_map>
#include <variant>
#include <vector>
#include <llvm/ADT/DirectedGraph.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/Support/DOTGraphTraits.h>

using ReactorInstance = mlir::rflow::analysis::ReactorInstance;
class ReactionFiringNode;
class ReactionFiringEdge;
class TopologicalIterator;

enum class RFGNodeType { FIRING = 1, SYNC = 2, DELAY = 3, INIT = 4 };
using RFGNodeData =
    std::variant<std::chrono::nanoseconds, std::pair<mlir::rflow::ReactionOp, ReactorInstance>, ReactorInstance>;

class ReactionFiringNode : public llvm::DGNode<ReactionFiringNode, ReactionFiringEdge> {
private:
  std::vector<ReactionFiringNode*> upstream_nodes_;
  // type of node and contained data
  RFGNodeType type_;
  RFGNodeData contained_;
  // scheduled core
  int assigned_core_ = -1;
  // at which logical time, this node occurs
  std::chrono::nanoseconds logical_time_ = std::chrono::nanoseconds::zero();

public:
  // Creates either a sync or delay node
  explicit ReactionFiringNode(RFGNodeType type, std::chrono::nanoseconds time)
      : type_(type)
      , contained_(time) {
    assert(type == RFGNodeType::SYNC || type == RFGNodeType::DELAY);
  }

  // Creates a reaction firing node
  explicit ReactionFiringNode(std::pair<mlir::rflow::ReactionOp, ReactorInstance> reaction)
      : type_(RFGNodeType::FIRING)
      , contained_(std::move(reaction)) {}

  // Creates a init node
  explicit ReactionFiringNode(const ReactorInstance& reactor_instance)
      : type_(RFGNodeType::INIT)
      , contained_(reactor_instance) {}

  [[nodiscard]] auto get_type() const -> RFGNodeType { return type_; }
  [[nodiscard]] auto get_time() const -> std::chrono::nanoseconds {
    return std::get<std::chrono::nanoseconds>(contained_);
  }
  [[nodiscard]] auto get_core() const -> int { return assigned_core_; }
  [[nodiscard]] auto get_logical_time() const -> std::chrono::nanoseconds { return logical_time_; }
  auto get_reaction() -> std::pair<mlir::rflow::ReactionOp, ReactorInstance>& {
    return std::get<std::pair<mlir::rflow::ReactionOp, ReactorInstance>>(contained_);
  }
  auto get_reactor_instance() -> ReactorInstance& { return std::get<ReactorInstance>(contained_); }
  void assign_logical_time(std::chrono::nanoseconds logical_time) { logical_time_ = logical_time; }
  void assign_core(int core) {
    assert(type_ == RFGNodeType::FIRING || type_ == RFGNodeType::INIT);
    assigned_core_ = core;
  }
  void register_upstream_node(ReactionFiringNode* upstream) { upstream_nodes_.push_back(upstream); }
  auto get_upstreams() -> std::vector<ReactionFiringNode*>& { return upstream_nodes_; }

  [[nodiscard]] auto isEqualTo(const ReactionFiringNode& N) const -> bool {
    // TASK nodes represent individual firings - each object is distinct even
    // if the same reaction fires again at a later logical time step.
    // For this reason, we compare the pointer in this case.
    if (type_ == RFGNodeType::FIRING) {
      return this == &N;
    }

    return type_ == N.type_ && contained_ == N.contained_;
  }
};

enum class ReactionFiringEdgeType { DATA_DEP = 1, ORDERING_DEP = 2, SYNC_DEP = 3 };

class ReactionFiringEdge : public llvm::DGEdge<ReactionFiringNode, ReactionFiringEdge> {
  ReactionFiringNode* source_node_ = nullptr;
  ReactionFiringEdgeType type_;
  mlir::Type data_type_;
  std::optional<std::size_t> downstream_port_index_;
  std::optional<std::size_t> upstream_port_index_;

public:
  explicit ReactionFiringEdge(ReactionFiringNode& target, ReactionFiringNode& source, ReactionFiringEdgeType type)
      : DGEdge<ReactionFiringNode, ReactionFiringEdge>(target)
      , source_node_(&source)
      , type_(type) {}

  [[nodiscard]] auto get_type() const -> ReactionFiringEdgeType { return type_; }
  [[nodiscard]] auto get_source() const -> ReactionFiringNode* { return source_node_; }
  [[nodiscard]] auto get_mlir_type() const -> mlir::Type { return data_type_; }
  void set_mlir_type(mlir::Type type) { data_type_ = type; }
  [[nodiscard]] auto get_downstream_port_index() const -> std::optional<std::size_t> { return downstream_port_index_; }
  void set_downstream_port_index(std::size_t idx) { downstream_port_index_ = idx; }
  [[nodiscard]] auto get_upstream_port_index() const -> std::optional<std::size_t> { return upstream_port_index_; }
  void set_upstream_port_index(std::size_t idx) { upstream_port_index_ = idx; }
};

// All make* methods register nodes/edges immediately — callers do not need
// separate addNode() / addEdge() calls.
class ReactionFiringGraph : public llvm::DirectedGraph<ReactionFiringNode, ReactionFiringEdge> {
public:
  std::vector<std::unique_ptr<ReactionFiringNode>> owned_nodes_;
  std::vector<std::unique_ptr<ReactionFiringEdge>> owned_edges_;
  // Loop-carried ordering constraints: (last_reaction, first_reaction) per reactor instance.
  // Not part of the DAG; used by the QSRIR emitter to emit backward sync points.
  std::vector<std::pair<ReactionFiringNode*, ReactionFiringNode*>> loop_back_edges_;

  class TopologicalIterator {
  public:
    using iterator_category = std::input_iterator_tag;
    using value_type = ReactionFiringNode;
    using difference_type = std::ptrdiff_t;
    using pointer = ReactionFiringNode*;
    using reference = ReactionFiringNode&;

    TopologicalIterator()
        : current_(nullptr)
        , current_core_(-1) {}

    explicit TopologicalIterator(const ReactionFiringGraph& g, std::size_t core)
        : current_(nullptr)
        , current_core_(core) {
      // Kahn's algorithm: seed in-degree map
      for (auto* node : g) {
        in_degree_[node] = 0;
      }
      for (auto* node : g) {
        for (auto* edge : node->getEdges()) {
          in_degree_[&edge->getTargetNode()]++;
        }
      }

      for (auto& [node, deg] : in_degree_) {
        if (deg == 0) {
          ready_.push_back(node);
        }
      }

      advance();
    }

    reference operator*() const { return *current_; }
    pointer operator->() const { return current_; }

    TopologicalIterator& operator++() {
      advance();
      return *this;
    }

    TopologicalIterator operator++(int) {
      TopologicalIterator tmp = *this;
      ++(*this);
      return tmp;
    }

    bool operator==(const TopologicalIterator& other) const { return current_ == other.current_; }

    bool operator!=(const TopologicalIterator& other) const { return !(*this == other); }

  private:
    void advance() {
      current_ = nullptr;
      while (!ready_.empty()) {
        auto* node = ready_.front();
        ready_.pop_front();
        for (auto* edge : node->getEdges()) {
          auto* succ = &edge->getTargetNode();
          if (--in_degree_[succ] == 0)
            ready_.push_back(succ);
        }
        if (node->get_core() == static_cast<int>(current_core_) || node->get_core() == -1) {
          current_ = node;
          break;
        }
      }
    }

    ReactionFiringNode* current_ = nullptr;
    std::deque<ReactionFiringNode*> ready_;
    std::unordered_map<ReactionFiringNode*, int> in_degree_;
    std::size_t current_core_ = 0;
  };

  auto makeSyncNode(std::chrono::nanoseconds offset) -> ReactionFiringNode* {
    owned_nodes_.push_back(std::make_unique<ReactionFiringNode>(RFGNodeType::SYNC, offset));
    auto* node = owned_nodes_.back().get();
    addNode(*node);
    return node;
  }

  auto makeDelayNode(std::chrono::nanoseconds offset) -> ReactionFiringNode* {
    owned_nodes_.push_back(std::make_unique<ReactionFiringNode>(RFGNodeType::DELAY, offset));
    auto* node = owned_nodes_.back().get();
    addNode(*node);
    return node;
  }

  auto makeTaskNode(std::pair<mlir::rflow::ReactionOp, ReactorInstance> reaction) -> ReactionFiringNode* {
    owned_nodes_.push_back(std::make_unique<ReactionFiringNode>(std::move(reaction)));
    auto* node = owned_nodes_.back().get();
    addNode(*node);
    return node;
  }

  auto makeInitNode(const ReactorInstance& reactor_instance) -> ReactionFiringNode* {
    owned_nodes_.push_back(std::make_unique<ReactionFiringNode>(reactor_instance));
    auto* node = owned_nodes_.back().get();
    addNode(*node);
    return node;
  }

  // Creates a directed edge source → target; deduplicates by target pointer.
  auto makeEdge(ReactionFiringNode& source, ReactionFiringNode& target, ReactionFiringEdgeType type)
      -> ReactionFiringEdge* {
    for (ReactionFiringEdge* e : source.getEdges())
      if (&e->getTargetNode() == &target)
        return e;
    owned_edges_.push_back(std::make_unique<ReactionFiringEdge>(target, source, type));
    auto* edge = owned_edges_.back().get();
    source.addEdge(*edge);
    target.register_upstream_node(&source);
    return edge;
  }

  [[nodiscard]] auto topo_begin(std::size_t core) const -> TopologicalIterator {
    return TopologicalIterator(*this, core);
  }
  static auto topo_end() -> TopologicalIterator { return {}; }

  auto generate_dot_file() -> std::string;
};

inline auto get_goethe_color(const int index) -> std::string {
  constexpr double golden_ratio_conjugate = 0.618033988749895;

  double hue = std::fmod(index * golden_ratio_conjugate, 1.0);
  double saturation = 0.85;
  double value = 0.90;

  double r = 0.0, g = 0.0, b = 0.0;

  const int h_i = static_cast<int>(hue * 6.0);
  double f = (hue * 6.0) - h_i;
  double p = value * (1.0 - saturation);
  double q = value * (1.0 - saturation * f);
  double t = value * (1.0 - saturation * (1.0 - f));

  switch (h_i % 6) {
  case 0:
    r = value;
    g = t;
    b = p;
    break;
  case 1:
    r = q;
    g = value;
    b = p;
    break;
  case 2:
    r = p;
    g = value;
    b = t;
    break;
  case 3:
    r = p;
    g = q;
    b = value;
    break;
  case 4:
    r = t;
    g = p;
    b = value;
    break;
  case 5:
    r = value;
    g = p;
    b = q;
    break;
  default:;
  }

  const int ir = static_cast<int>(r * 255.0);
  const int ig = static_cast<int>(g * 255.0);
  const int ib = static_cast<int>(b * 255.0);

  // Format into a standard hex string with leading zeros
  std::ostringstream oss;
  oss << "#" << std::uppercase << std::hex << std::setw(2) << std::setfill('0') << ir << std::setw(2)
      << std::setfill('0') << ig << std::setw(2) << std::setfill('0') << ib;

  return oss.str();
}

namespace llvm {

template <> struct GraphTraits<ReactionFiringNode*> {
  using NodeRef = ReactionFiringNode*;

  struct EdgeToNode {
    NodeRef operator()(ReactionFiringEdge* E) const { return &E->getTargetNode(); }
  };
  using ChildIteratorType = llvm::mapped_iterator<ReactionFiringNode::iterator, EdgeToNode>;

  static NodeRef getEntryNode(ReactionFiringNode* N) { return N; }
  static ChildIteratorType child_begin(NodeRef N) { return map_iterator(N->begin(), EdgeToNode{}); }
  static ChildIteratorType child_end(NodeRef N) { return map_iterator(N->end(), EdgeToNode{}); }
};

template <> struct GraphTraits<ReactionFiringGraph*> : public GraphTraits<ReactionFiringNode*> {
  using nodes_iterator = llvm::DirectedGraph<ReactionFiringNode, ReactionFiringEdge>::iterator;

  static NodeRef getEntryNode(ReactionFiringGraph* G) { return G->begin() != G->end() ? *G->begin() : nullptr; }
  static nodes_iterator nodes_begin(ReactionFiringGraph* G) { return G->begin(); }
  static nodes_iterator nodes_end(ReactionFiringGraph* G) { return G->end(); }
  static unsigned size(ReactionFiringGraph* G) { return G->size(); }
};

template <> struct DOTGraphTraits<ReactionFiringGraph*> : public DefaultDOTGraphTraits {
  using DefaultDOTGraphTraits::DefaultDOTGraphTraits;

  static std::string getGraphName(const ReactionFiringGraph*) { return "Static Schedule"; }

  static std::string getNodeLabel(ReactionFiringNode* N, ReactionFiringGraph*) {
    if (N->get_type() == RFGNodeType::SYNC) {
      return "SYNC\\nt=" + std::to_string(N->get_time().count()) + "ns";
    }
    if (N->get_type() == RFGNodeType::DELAY) {
      return "DELAY\\nt=" + std::to_string(N->get_time().count()) + "ns";
    }
    if (N->get_type() == RFGNodeType::INIT) {
      return "INIT\\n" + N->get_reactor_instance().to_string();
    }
    auto& [reaction_op, ri] = N->get_reaction();
    std::string label = ri.to_string();
    if (auto sym = reaction_op.getSymName())
      label += sym->str();
    else
      label += "reaction";
    return label;
  }

  static std::string getNodeAttributes(ReactionFiringNode* N, ReactionFiringGraph*) {
    if (N->get_type() == RFGNodeType::SYNC) {
      return "shape=box,style=filled,fillcolor=lightblue";
    }
    if (N->get_type() == RFGNodeType::FIRING) {
      llvm::errs() << "Color: " << N->get_core() << "\n";
      const char* color;
      if (N->get_core() == -1) {
        color = "#ff0000";
      } else {
        color = get_goethe_color(N->get_core()).c_str();
      }
      return std::string("shape=ellipse,style=filled,fillcolor=\"") + color + "\"";
    }
    return "shape=ellipse";
  }
};

} // namespace llvm

#endif // RFLOW_TO_MLIR_RFG_HPP
