//
// Created by tanneberger on 7/29/26.
//

#ifndef RFLOW_MLIR_RFLOW_DAG_HPP
#define RFLOW_MLIR_RFLOW_DAG_HPP

#include "rflow-analysis/elements/upstream.hpp"
#include <chrono>
#include <memory>
#include <vector>
#include <variant>
#include <llvm/ADT/DirectedGraph.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/Support/DOTGraphTraits.h>

using ReactorInstance = mlir::rflow::analysis::ReactorInstance;

class ReactorDAGNode;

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
      , contained_(reaction) {}

  auto get_type() -> StaticScheduleNodeType { return type_; }
  auto get_reaction() -> std::pair<mlir::rflow::ReactionOp, ReactorInstance> {
    return std::get<std::pair<mlir::rflow::ReactionOp, ReactorInstance>>(contained_);
  }
};

class StaticScheduleEdge : public llvm::DGEdge<StaticScheduleNode, StaticScheduleEdge> {
public:
  explicit StaticScheduleEdge(StaticScheduleNode& target)
      : DGEdge<StaticScheduleNode, StaticScheduleEdge>(target) {}
};

class StaticSchedule : public llvm::DirectedGraph<StaticScheduleNode, StaticScheduleEdge> {
private:
  std::vector<std::unique_ptr<StaticScheduleNode>> owned_nodes_;
  std::vector<std::unique_ptr<StaticScheduleEdge>> owned_edges_;

public:
  StaticScheduleNode* makeSyncNode(std::chrono::nanoseconds offset) {
    owned_nodes_.push_back(std::make_unique<StaticScheduleNode>(offset));
    return owned_nodes_.back().get();
  }
  StaticScheduleNode* makeReactionNode(std::pair<mlir::rflow::ReactionOp, ReactorInstance> reaction) {
    owned_nodes_.push_back(std::make_unique<StaticScheduleNode>(reaction));
    return owned_nodes_.back().get();
  }

  StaticScheduleEdge* makeEdge(StaticScheduleNode& source, StaticScheduleNode& target) {
    owned_edges_.push_back(std::make_unique<StaticScheduleEdge>(target));
    return owned_edges_.back().get();
  }

  auto generate_dot_file() -> std::string;
  auto generate_files() -> std::string;
};

#endif // RFLOW_MLIR_RFLOW_DAG_HPP
