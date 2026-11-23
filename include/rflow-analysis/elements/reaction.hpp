/// Analysis helpers for reaction elements.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#ifndef RFLOW_ANALYSIS_REACTION_HPP
#define RFLOW_ANALYSIS_REACTION_HPP

#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowTypes.h"

#include <mlir/Support/Timing.h>

namespace mlir {
namespace rflow {
namespace analysis {

/// @brief Count the number of sources in a reaction.
///        Sources are the values that activate this reaction.
/// @param reaction The reaction to analyze.
/// @return Number of sources.
unsigned countSources(ReactionOp reaction);

/// @brief Count the number of effects in a reaction.
///        Effects are values that this reaction produces.
/// @param reaction The reaction to analyze.
/// @return Number of effects.
unsigned countEffects(ReactionOp reaction);

/// @brief Count how many reactions are activated by a given startup event
///        value (the value appears in a reaction's `sources` group).
unsigned countStartupEffects(mlir::Value startupVal, ReactorOp reactor);

/// @brief Count how many reactions are activated by a given shutdown event.
unsigned countShutdownEffects(mlir::Value shutdownVal, ReactorOp reactor);

/// @brief Count how many reactions observe a shutdown event.
unsigned countShutdownObservers(mlir::Value shutdownVal, ReactorOp reactor);

/// @brief Count how many reactions are activated by a given timer value.
unsigned countTimerEffects(mlir::Value timerVal, ReactorOp reactor);

auto getTimerSources(ReactionOp reaction_op) -> std::vector<TimerOp>;

/// @brief Count how many reactions observe a timer without being activated by it.
unsigned countTimerObservers(mlir::Value timerVal, ReactorOp reactor);

/// @brief Count how many reactions are declared before the given reaction
///        inside its parent reactor. This is the reaction's priority index.
/// @param reaction The reaction to compute the index for.
/// @param reactor The enclosing reactor to search within.
/// @return Zero-based index of the reaction among its siblings.
unsigned countPrecedingReactions(ReactionOp reaction, ReactorOp reactor);

/// How a reaction refers to a value.
enum class ReactionRole { Source, Observer, Effect };

/// @brief The `rflow.get_port` that `value` comes from, if it is a port of a
///        child instance; null for local ports, timers and actions.
GetPortOp getChildPort(mlir::Value value);

/// @brief Count how many reactions of the instance's parent refer to port
///        `port` of `instance` in `role`. reactor-uc sizes the child port's
///        parent effect, observer or source array by this number.
unsigned countChildPortReactions(InstanceOp instance, unsigned port, bool isOutput, ReactionRole role);

} // namespace analysis
} // namespace rflow
} // namespace mlir

#endif // RFLOW_ANALYSIS_REACTION_HPP
