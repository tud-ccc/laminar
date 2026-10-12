//
// Created by tanneberger on 7/29/26.
//

#ifndef RFLOW_MLIR_RFLOW_DAG_HPP
#define RFLOW_MLIR_RFLOW_DAG_HPP

#include "rflow-analysis/elements/upstream.hpp"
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
enum class StaticScheduleNodeType { FIRING = 1, SYNC = 2, DELAY = 3, INIT = 4 };

class ReactionFiringNode : public llvm::DGNode<ReactionFiringNode, ReactionFiringEdge> {
private:
  std::vector<ReactionFiringNode*> upstream_nodes_;
  using SSNodeData =
      std::variant<std::chrono::nanoseconds, std::pair<mlir::rflow::ReactionOp, ReactorInstance>, ReactorInstance>;
  StaticScheduleNodeType type_;
  SSNodeData contained_;
  int assigned_core_ = -1;
  std::chrono::nanoseconds logical_time_ = std::chrono::nanoseconds::zero();

public:
  explicit ReactionFiringNode(StaticScheduleNodeType type, std::chrono::nanoseconds time)
      : type_(type)
      , contained_(time) {
    assert(type != StaticScheduleNodeType::FIRING);
  }
  explicit ReactionFiringNode(std::pair<mlir::rflow::ReactionOp, ReactorInstance> reaction)
      : type_(StaticScheduleNodeType::FIRING)
      , contained_(std::move(reaction)) {}

  explicit ReactionFiringNode(const ReactorInstance& reactor_instance)
      : type_(StaticScheduleNodeType::INIT)
      , contained_(reactor_instance) {}

  auto get_type() const -> StaticScheduleNodeType { return type_; }
  auto get_time() const -> std::chrono::nanoseconds { return std::get<std::chrono::nanoseconds>(contained_); }
  auto get_core() const -> int { return assigned_core_; }
  auto get_logical_time() const -> std::chrono::nanoseconds { return logical_time_; }
  auto get_reaction() -> std::pair<mlir::rflow::ReactionOp, ReactorInstance>& {
    return std::get<std::pair<mlir::rflow::ReactionOp, ReactorInstance>>(contained_);
  }
  auto get_reactor_instance() -> ReactorInstance& { return std::get<ReactorInstance>(contained_); }
  void assign_logical_time(std::chrono::nanoseconds logical_time) { logical_time_ = logical_time; }
  void assign_core(int core) {
    assert(type_ == StaticScheduleNodeType::FIRING || type_ == StaticScheduleNodeType::INIT);
    assigned_core_ = core;
  }
  void register_upstream_node(ReactionFiringNode* upstream) { upstream_nodes_.push_back(upstream); }
  auto get_upstreams() -> std::vector<ReactionFiringNode*>& { return upstream_nodes_; }

  bool isEqualTo(const ReactionFiringNode& N) const {
    // TASK nodes represent individual firings — each object is distinct even
    // if the same reaction fires again at a later logical time step.
    if (type_ == StaticScheduleNodeType::FIRING)
      return this == &N;
    return type_ == N.type_ && contained_ == N.contained_;
  }
};

enum class ReactionFiringEdgeType { DATA_DEP = 1, ORDERING_DEP = 2, SYNC_DEP = 3 };

class ReactionFiringEdge : public llvm::DGEdge<ReactionFiringNode, ReactionFiringEdge> {
  ReactionFiringNode* source_node_ = nullptr;
  ReactionFiringEdgeType type_;
  mlir::Type data_type_;

public:
  explicit ReactionFiringEdge(ReactionFiringNode& target, ReactionFiringNode& source, ReactionFiringEdgeType type)
      : DGEdge<ReactionFiringNode, ReactionFiringEdge>(target)
      , source_node_(&source)
      , type_(type) {}

  auto get_type() const -> ReactionFiringEdgeType { return type_; }
  auto get_source() -> ReactionFiringNode* { return source_node_; }
  auto get_mlir_type() -> mlir::Type { return data_type_; }
  void set_mlir_type(mlir::Type type) { data_type_ = type; }
};

// All make* methods register nodes/edges immediately — callers do not need
// separate addNode() / addEdge() calls.
class ReactionFiringGraph : public llvm::DirectedGraph<ReactionFiringNode, ReactionFiringEdge> {
public:
  std::vector<std::unique_ptr<ReactionFiringNode>> owned_nodes_;
  std::vector<std::unique_ptr<ReactionFiringEdge>> owned_edges_;

  class TopologicalIterator {
  public:
    using iterator_category = std::input_iterator_tag;
    using value_type = ReactionFiringNode;
    using difference_type = std::ptrdiff_t;
    using pointer = ReactionFiringNode*;
    using reference = ReactionFiringNode&;

    TopologicalIterator()
        : reaction_firing_graph_(nullptr)
        , current_(nullptr)
        , current_core_(-1) {}

    explicit TopologicalIterator(const ReactionFiringGraph& g, std::size_t core)
        : reaction_firing_graph_(&g)
        , current_(nullptr)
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
      if (ready_.empty()) {
        current_ = nullptr;
        return;
      }
      while (!ready_.empty()) {
        current_ = ready_.front();
        ready_.pop_front();
        for (auto* edge : current_->getEdges()) {
          auto* succ = &edge->getTargetNode();
          if (--in_degree_[succ] == 0)
            ready_.push_back(succ);
        }
        // llvm::errs() << "Advance: Current Core: " << current_->get_core() << " / " << current_core_ << "\n";
        if (current_->get_core() == static_cast<int>(current_core_) or current_->get_core() == -1) {
          break;
        }
      }
    }

    const ReactionFiringGraph* reaction_firing_graph_ = nullptr;
    ReactionFiringNode* current_ = nullptr;
    std::deque<ReactionFiringNode*> ready_;
    std::unordered_map<ReactionFiringNode*, int> in_degree_;
    std::size_t current_core_ = 0;
  };

  ReactionFiringNode* makeSyncNode(std::chrono::nanoseconds offset) {
    owned_nodes_.push_back(std::make_unique<ReactionFiringNode>(StaticScheduleNodeType::SYNC, offset));
    auto* node = owned_nodes_.back().get();
    addNode(*node);
    return node;
  }

  ReactionFiringNode* makeDelayNode(std::chrono::nanoseconds offset) {
    owned_nodes_.push_back(std::make_unique<ReactionFiringNode>(StaticScheduleNodeType::DELAY, offset));
    auto* node = owned_nodes_.back().get();
    addNode(*node);
    return node;
  }

  ReactionFiringNode* makeTaskNode(std::pair<mlir::rflow::ReactionOp, ReactorInstance> reaction) {
    owned_nodes_.push_back(std::make_unique<ReactionFiringNode>(std::move(reaction)));
    auto* node = owned_nodes_.back().get();
    addNode(*node);
    return node;
  }

  ReactionFiringNode* makeInitNode(ReactorInstance reactor_instance) {
    owned_nodes_.push_back(std::make_unique<ReactionFiringNode>(reactor_instance));
    auto* node = owned_nodes_.back().get();
    addNode(*node);
    return node;
  }

  // Creates a directed edge source → target; deduplicates by target pointer.
  ReactionFiringEdge* makeEdge(ReactionFiringNode& source, ReactionFiringNode& target, ReactionFiringEdgeType type) {
    for (ReactionFiringEdge* e : source.getEdges())
      if (&e->getTargetNode() == &target)
        return e;
    owned_edges_.push_back(std::make_unique<ReactionFiringEdge>(target, source, type));
    auto* edge = owned_edges_.back().get();
    source.addEdge(*edge);
    target.register_upstream_node(&source);
    return edge;
  }

  auto topo_begin(std::size_t core) const -> TopologicalIterator { return TopologicalIterator(*this, core); }
  auto topo_end() const -> TopologicalIterator { return TopologicalIterator(); }

  void assign_cores(std::size_t max_cores);
  auto generate_dot_file() -> std::string;
};

// ---------------------------------------------------------------------------
// GraphTraits + DOTGraphTraits — same infrastructure as ReactorDAG / SSFA
// ---------------------------------------------------------------------------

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
    if (N->get_type() == StaticScheduleNodeType::SYNC) {
      return "SYNC\\nt=" + std::to_string(N->get_time().count()) + "ns";
    }
    if (N->get_type() == StaticScheduleNodeType::DELAY) {
      return "DELAY\\nt=" + std::to_string(N->get_time().count()) + "ns";
    }
    if (N->get_type() == StaticScheduleNodeType::INIT) {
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
    if (N->get_type() == StaticScheduleNodeType::SYNC) {
      return "shape=box,style=filled,fillcolor=lightblue";
    }
    if (N->get_type() == StaticScheduleNodeType::FIRING) {
      const char* colors[] = {"#ff0000", "#00ff00", "#0000ff"};
      llvm::errs() << "Color: " << N->get_core() << "\n";
      const char* color;
      if (N->get_core() == -1) {
        color = "#ff0000";
      } else {
        color = colors[N->get_core()];
      }
      return std::string("shape=ellipse,style=filled,fillcolor=\"") + color + "\"";
    }
    return "shape=ellipse";
  }
};

} // namespace llvm

#endif // RFLOW_MLIR_RFLOW_DAG_HPP
