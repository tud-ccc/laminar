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

/// Find all reactions that could produce values arriving at the given input
/// port.
///
/// The input port is given as the BlockArgument of a ReactorOp (the value a
/// reaction lists in its `sources`).  The function resolves the correct input
/// port index from the block argument, accounting for parameters that precede
/// ports in the entry block, then traces backward through all connection paths.
///
/// Tracing rules:
///   - For an input port: follow ConnectOps targeting this instance/port.
///     Source "self"   → recurse on the parent's input port (hierarchy up).
///     Source sibling  → recurse on the sibling's output port.
///   - For an output port: find reactions with the port name in `effects`
///     (direct producers) and follow child→self output forwarding recursively.
///
/// At each output port only the DIRECT producer reactions are collected —
/// the function does not trace further back through a producer's own inputs.
/// All connection paths are explored, so every potential producer is found.
///
/// @param input_port    The BlockArgument representing the input port.
/// @param reactor_type  The reactor type definition containing this port.
/// @param instance_path Dotted path to this instance, e.g. "federate.child".
/// @param module        The module containing all reactor definitions.
/// @return All upstream reactions with cumulative connection delays.
std::vector<UpstreamReaction> findUpstreamReactions(mlir::Value input_port,
                                                    mlir::rflow::ReactorOp reactor_type,
                                                    mlir::rflow::InstanceOp instance_op,
                                                    mlir::ModuleOp module);

} // namespace mlir::rflow::analysis

#endif // RFLOW_ANALYSIS_UPSTREAM_HPP
