/// Analysis helpers for action elements.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#ifndef RFLOW_ANALYSIS_ACTION_HPP
#define RFLOW_ANALYSIS_ACTION_HPP

#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowTypes.h"

namespace mlir {
namespace rflow {
namespace analysis {

/// @brief Count how many reactions are triggered by a given action value.
/// @param actionVal The SSA value representing the action.
/// @param reactor The enclosing reactor to search within.
/// @return Number of reactions triggered by this action.
unsigned countActionEffects(mlir::Value actionVal, ReactorOp reactor);

/// @brief Count how many reactions can schedule a given action.
///        Here, "sources" means source reactions for the action, not the
///        reaction's `sources` operand group. These reactions declare the
///        action in their `effects` group.
/// @param actionVal The SSA value representing the action.
/// @param reactor The enclosing reactor to search within.
/// @return Number of reactions that schedule this action.
unsigned countActionSources(mlir::Value actionVal, ReactorOp reactor);

/// @brief Count how many reactions observe a given action value.
///        Observers read the action without being triggered by it.
/// @param actionVal The SSA value representing the action.
/// @param reactor The enclosing reactor to search within.
/// @return Number of reactions that observe this action.
unsigned countActionObservers(mlir::Value actionVal, ReactorOp reactor);

} // namespace analysis
} // namespace rflow
} // namespace mlir

#endif // RFLOW_ANALYSIS_ACTION_HPP
