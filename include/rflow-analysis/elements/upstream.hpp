/// Upstream connection tracing utility.
///
/// Given a downstream reaction's trigger port (an input port of some instance),
/// findUpstream recursively traces backward through connection chains — across
/// hierarchy levels and through "self" port forwarding — to find all reactions
/// that produce values arriving at that port, with cumulative delay.
///
/// @file

#ifndef RFLOW_ANALYSIS_UPSTREAM_HPP
#define RFLOW_ANALYSIS_UPSTREAM_HPP

#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"

#include <chrono>
#include <string>
#include <vector>

namespace mlir::rflow::analysis {

/// A port at a specific instance path in the hierarchy.
struct PortRef {
  std::string path;       ///< Dotted instance path, e.g. "federate.child"
  unsigned port_idx;      ///< Port index within that instance's reactor type
  bool is_input;          ///< true = input port, false = output port
};

/// An upstream reaction found by tracing connections backward.
struct UpstreamReaction {
  mlir::Operation* reaction_op;         ///< The producing (upstream) reaction
  std::string path;                     ///< Instance path of the reactor containing it
  std::chrono::nanoseconds total_delay; ///< Cumulative 'after' delay along the chain
};

/// Trace upstream from a port to find all reactions that produce values
/// arriving at that port.
///
/// For an INPUT port (the downstream reaction's trigger):
///   Search the container body for ConnectOps whose dest matches this instance
///   and port.  For each, recurse on the source side:
///     - "self"  → parent's input port is forwarded; recurse on parent input.
///     - sibling → recurse on the sibling's output port.
///
/// For an OUTPUT port (tracing into an instance's output):
///   1. Find reactions in the reactor type with the output name in `effects`.
///   2. Find internal ConnectOps where dest == "self" (child output forwarded
///      to this reactor's output); recurse on the child's output port.
///
/// Cycle detection prevents infinite recursion on malformed cyclic forwarding.
///
/// @param port      The port to trace from.
/// @param module    The module containing all reactor definitions.
/// @param acc_delay Delay accumulated so far (used internally for recursion).
/// @return Vector of upstream reactions with cumulative delays.
std::vector<UpstreamReaction> findUpstream(const PortRef& port, ModuleOp module,
                                           std::chrono::nanoseconds acc_delay = {});

} // namespace mlir::rflow::analysis

#endif // RFLOW_ANALYSIS_UPSTREAM_HPP
