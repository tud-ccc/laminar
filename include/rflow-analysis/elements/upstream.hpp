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

/// An upstream reaction found by tracing connections backward.
struct UpstreamReaction {
  mlir::Operation* reaction_op;         ///< The producing (upstream) reaction
  std::chrono::nanoseconds total_delay; ///< Cumulative 'after' delay along the chain
};

auto findUpstreamReactions(mlir::Value port, mlir::rflow::ReactorOp reactor_op, mlir::rflow::InstanceOp instance_op,
                           mlir::ModuleOp module) -> std::vector<UpstreamReaction>;

} // namespace mlir::rflow::analysis

#endif // RFLOW_ANALYSIS_UPSTREAM_HPP
