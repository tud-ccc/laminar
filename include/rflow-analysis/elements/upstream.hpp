/// Upstream connection tracing utility.
///
/// Given an input port of a reactor instance, findUpstreamReactions traces
/// backward through connection chains — across hierarchy levels and through
/// "self" port forwarding — to find all reactions that could produce a value
/// arriving at that input port, with cumulative connection delay.
///
/// @file

#ifndef RFLOW_ANALYSIS_UPSTREAM_HPP
#define RFLOW_ANALYSIS_UPSTREAM_HPP

#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"

#include <chrono>
#include <string>
#include <vector>

namespace mlir::rflow::analysis {

class ReactorInstance {
private:
  std::vector<std::pair<mlir::rflow::InstanceOp, mlir::rflow::ReactorOp>> hierarchy_;

public:
  ReactorInstance() noexcept {}

  void add(mlir::rflow::InstanceOp instance_op, mlir::rflow::ReactorOp reactor_op) {
    if (!hierarchy_.empty()) {
      // assert(instance_op.getParentOp() == reactor_op);
    } else {
      // assert(instance_op.getParentOp<mlir::rflow::DeploymentOp>());
    }
    hierarchy_.push_back(std::make_pair(instance_op, reactor_op));
  }

  auto current_instance() noexcept -> mlir::rflow::InstanceOp { return hierarchy_.back().first; }

  auto current_reactor() noexcept -> mlir::rflow::ReactorOp { return hierarchy_.back().second; }

  auto parent_reactor() noexcept -> mlir::rflow::ReactorOp { return (hierarchy_.end() - 1)->second; }

  /// Return a new ReactorInstance at the same hierarchy level with a different
  /// leaf instance — i.e., the source of a sibling connection.
  auto sibling(mlir::rflow::InstanceOp instance_op, mlir::rflow::ReactorOp reactor_op) const -> ReactorInstance {
    ReactorInstance result;
    for (std::size_t i = 0; i + 1 < hierarchy_.size(); ++i)
      result.hierarchy_.push_back(hierarchy_[i]);
    result.add(instance_op, reactor_op);
    return result;
  }

  auto operator==(const ReactorInstance& a) const noexcept -> bool {
    if (a.hierarchy_.size() != hierarchy_.size()) {
      return false;
    }
    for (std::size_t i = 0; i < hierarchy_.size(); ++i) {
      if (hierarchy_[i].first != a.hierarchy_[i].first || hierarchy_[i].second != a.hierarchy_[i].second) {
        return false;
      }
    }
    return true;
  }
  auto to_string() const noexcept -> std::string {
    std::string out;
    for (auto hierarchy : hierarchy_) {
      out += hierarchy.second.getSymName();
      out += ".";
    }
    return out;
  }
};

/// An upstream reaction found by tracing connections backward.
struct UpstreamReaction {
  mlir::Operation* reaction_op;
  std::chrono::nanoseconds total_delay;
  ReactorInstance reactor_instance;
};

auto findUpstreamReactionsFromPort(ReactorInstance reactor_instance, mlir::Value port, mlir::ModuleOp module)
    -> std::vector<UpstreamReaction>;

auto findUpstreamReactionsFromReaction(ReactorInstance reactor_instance, mlir::rflow::ReactionOp reaction_op,
                                       mlir::ModuleOp module) -> std::vector<UpstreamReaction>;

} // namespace mlir::rflow::analysis

#endif // RFLOW_ANALYSIS_UPSTREAM_HPP
