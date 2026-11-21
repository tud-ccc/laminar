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
#include <ranges>
#include <string>
#include <vector>

namespace mlir::rflow::analysis {

class ReactorInstance {
private:
  std::vector<std::pair<mlir::rflow::InstanceOp, mlir::rflow::ReactorOp>> hierarchy_;

public:
  ReactorInstance() noexcept = default;

  void add(mlir::rflow::InstanceOp instance_op, mlir::rflow::ReactorOp reactor_op) {
    if (!hierarchy_.empty()) {
      // assert(instance_op.getParentOp() == reactor_op);
    } else {
      // assert(instance_op.getParentOp<mlir::rflow::DeploymentOp>());
    }
    hierarchy_.emplace_back(instance_op, reactor_op);
  }

  [[nodiscard]] auto current_instance() const noexcept -> mlir::rflow::InstanceOp { return hierarchy_.back().first; }
  [[nodiscard]] auto current_reactor() const noexcept -> mlir::rflow::ReactorOp { return hierarchy_.back().second; }

  /// Return a new ReactorInstance at the same hierarchy level with a different
  /// leaf instance — i.e., the source of a sibling connection.
  [[nodiscard]] auto sibling(mlir::rflow::InstanceOp instance_op, mlir::rflow::ReactorOp reactor_op) const
      -> ReactorInstance {
    ReactorInstance result;
    for (std::size_t i = 0; i + 1 < hierarchy_.size(); ++i)
      result.hierarchy_.push_back(hierarchy_[i]);
    result.add(instance_op, reactor_op);
    return result;
  }

  /// Return a new ReactorInstance with one additional child level appended.
  [[nodiscard]] auto child(mlir::rflow::InstanceOp instance_op, mlir::rflow::ReactorOp reactor_op) const
      -> ReactorInstance {
    ReactorInstance result = *this;
    result.hierarchy_.emplace_back(instance_op, reactor_op);
    return result;
  }

  /// Return a ReactorInstance with the deepest hierarchy level removed.
  /// Returns nullopt if already at the top (nothing to go up to).
  [[nodiscard]] auto parent_context() const -> std::optional<ReactorInstance> {
    if (hierarchy_.size() <= 1)
      return std::nullopt;
    ReactorInstance result;
    for (std::size_t i = 0; i + 1 < hierarchy_.size(); ++i)
      result.hierarchy_.push_back(hierarchy_[i]);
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
  auto to_string(const char* delimiter = ".") const noexcept -> std::string {
    std::string out;
    for (const auto& reactor_op : hierarchy_ | std::views::values) {
      out += reactor_op->getAttrOfType<StringAttr>("sym_name").str();
      out += delimiter;
    }
    return out;
  }

  /// Build a unique path string using instance names (from NameLoc) rather than
  /// reactor type names, so that multiple instances of the same type produce
  /// distinct identifiers.
  auto instance_path(const char* delimiter = "_") const noexcept -> std::string {
    std::string out;
    for (auto& [instance_op, reactor_op] : hierarchy_) {
      // Copy into mutable locals — MLIR op wrapper accessors are not const-qualified.
      if (auto name_loc = mlir::dyn_cast<mlir::NameLoc>(instance_op->getLoc()))
        out += name_loc.getName().str();
      else
        out += reactor_op->getAttrOfType<StringAttr>("sym_name").str();
      out += delimiter;
    }
    return out;
  }
};

/// An upstream reaction found by tracing connections backward.
struct UpstreamReaction {
  mlir::Operation* reaction_op;
  std::chrono::nanoseconds total_delay;
  ReactorInstance reactor_instance;
  /// Index of the effect in the upstream reaction's effects list that carries this connection.
  std::size_t upstream_effect_index = 0;
};

/// Trace upstreams for a single source value from a reaction's getSources() list.
/// Handles both block-argument ports and child-output GetPortOp cases.
auto findUpstreamReactionsFromPortValue(ReactorInstance reactor_instance, mlir::Value src_val,
                                        mlir::ModuleOp module) -> std::vector<UpstreamReaction>;

} // namespace mlir::rflow::analysis

#endif // RFLOW_ANALYSIS_UPSTREAM_HPP
