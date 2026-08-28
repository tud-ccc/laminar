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

class StaticScheduleNode;
class StaticScheduleEdge;
class TopologicalIterator;
enum class StaticScheduleNodeType { TASK = 1, SYNC = 2, DUMMY = 3 };

class StaticScheduleNode : public llvm::DGNode<StaticScheduleNode, StaticScheduleEdge> {
private:
  std::vector<StaticScheduleNode*> upstream_nodes_;
  using SSNodeData = std::variant<std::chrono::nanoseconds, std::pair<mlir::rflow::ReactionOp, ReactorInstance>>;
  StaticScheduleNodeType type_;
  SSNodeData contained_;
  int assigned_core_ = -1;
  std::chrono::nanoseconds logical_time_ = std::chrono::nanoseconds::zero();

public:
  explicit StaticScheduleNode(std::chrono::nanoseconds time)
      : type_(StaticScheduleNodeType::SYNC)
      , contained_(time) {}
  explicit StaticScheduleNode(std::pair<mlir::rflow::ReactionOp, ReactorInstance> reaction)
      : type_(StaticScheduleNodeType::TASK)
      , contained_(std::move(reaction)) {}

  auto get_type() const -> StaticScheduleNodeType { return type_; }
  auto get_time() const -> std::chrono::nanoseconds { return std::get<std::chrono::nanoseconds>(contained_); }
  auto get_core() const -> int { return assigned_core_; }
  auto get_logical_time() const -> std::chrono::nanoseconds { return logical_time_; }
  auto get_reaction() -> std::pair<mlir::rflow::ReactionOp, ReactorInstance>& {
    return std::get<std::pair<mlir::rflow::ReactionOp, ReactorInstance>>(contained_);
  }
  void assign_logical_time(std::chrono::nanoseconds logical_time) { logical_time_ = logical_time; }
  void assign_core(std::size_t core) {
    assert(type_ == StaticScheduleNodeType::TASK);
    assigned_core_ = core;
  }
  void register_upstream_node(StaticScheduleNode* upstream) { upstream_nodes_.push_back(upstream); }
  auto get_upstreams() -> std::vector<StaticScheduleNode*>& { return upstream_nodes_; }

  bool isEqualTo(const StaticScheduleNode& N) const {
    // TASK nodes represent individual firings — each object is distinct even
    // if the same reaction fires again at a later logical time step.
    if (type_ == StaticScheduleNodeType::TASK)
      return this == &N;
    return type_ == N.type_ && contained_ == N.contained_;
  }
};

enum class StaticScheduleEdgeType { DATA_DEP = 1, ORDERING_DEP = 2, SYNC_DEP = 3 };

class StaticScheduleEdge : public llvm::DGEdge<StaticScheduleNode, StaticScheduleEdge> {
  StaticScheduleNode* source_node_ = nullptr;
  StaticScheduleEdgeType type_;
  mlir::Type data_type_;

public:
  explicit StaticScheduleEdge(StaticScheduleNode& target, StaticScheduleNode& source, StaticScheduleEdgeType type)
      : DGEdge<StaticScheduleNode, StaticScheduleEdge>(target)
      , source_node_(&source)
      , type_(type) {}

  auto get_type() const -> StaticScheduleEdgeType { return type_; }
  auto get_source() -> StaticScheduleNode* { return source_node_; }
  auto get_mlir_type() -> mlir::Type { return data_type_; }
  void set_mlir_type(mlir::Type type) { data_type_ = type; }
};

// All make* methods register nodes/edges immediately — callers do not need
// separate addNode() / addEdge() calls.
class StaticSchedule : public llvm::DirectedGraph<StaticScheduleNode, StaticScheduleEdge> {
public:
  std::vector<std::unique_ptr<StaticScheduleNode>> owned_nodes_;
  std::vector<std::unique_ptr<StaticScheduleEdge>> owned_edges_;

  class TopologicalIterator {
  public:
    using iterator_category = std::input_iterator_tag;
    using value_type = StaticScheduleNode;
    using difference_type = std::ptrdiff_t;
    using pointer = StaticScheduleNode*;
    using reference = StaticScheduleNode&;

    TopologicalIterator()
        : static_schedule_(nullptr)
        , current_(nullptr)
        , current_core_(-1) {}

    explicit TopologicalIterator(const StaticSchedule& g, std::size_t core)
        : static_schedule_(&g)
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
        if (current_->get_core() == current_core_ or current_->get_core() == -1) {
          break;
        }
      }
    }

    const StaticSchedule* static_schedule_;
    StaticScheduleNode* current_;
    std::deque<StaticScheduleNode*> ready_;
    std::unordered_map<StaticScheduleNode*, int> in_degree_;
    std::size_t current_core_;
  };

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
  StaticScheduleEdge* makeEdge(StaticScheduleNode& source, StaticScheduleNode& target, StaticScheduleEdgeType type) {
    for (StaticScheduleEdge* e : source.getEdges())
      if (&e->getTargetNode() == &target)
        return e;
    owned_edges_.push_back(std::make_unique<StaticScheduleEdge>(target, source, type));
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
    if (N->get_type() == StaticScheduleNodeType::SYNC) {
      return "shape=box,style=filled,fillcolor=lightblue";
    }
    if (N->get_type() == StaticScheduleNodeType::TASK) {
      char* colors[] = {"#ff0000", "#00ff00", "#0000ff"};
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
