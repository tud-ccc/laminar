/// Analysis helpers for reaction elements.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#ifndef RFLOW_ANALYSIS_REACTION_HPP
#define RFLOW_ANALYSIS_REACTION_HPP

#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowTypes.h"

namespace mlir {
namespace rflow {
namespace analysis {

/// @brief Count the number of source operands in a reaction.
///        Sources are the values that trigger this reaction.
/// @param reaction The reaction to analyze.
/// @return Number of source operands.
unsigned countSources(ReactionOp reaction);

/// @brief Count the number of effect operands in a reaction.
///        Effects are values that this reaction produces or triggers.
/// @param reaction The reaction to analyze.
/// @return Number of effect operands.
unsigned countEffects(ReactionOp reaction);

/// @brief Count how many reactions are triggered by a given startup/trigger
///        value (the value appears in a reaction's `sources` group).
unsigned countStartupEffects(mlir::Value startupVal, ReactorOp reactor);

/// @brief Count how many reactions are triggered by a given timer value.
unsigned countTimerEffects(mlir::Value timerVal, ReactorOp reactor);

/// @brief Count how many reactions observe (but are not triggered by) a timer.
unsigned countTimerObservers(mlir::Value timerVal, ReactorOp reactor);

/// @brief Count how many reactions are declared before the given reaction
///        inside its parent reactor. This is the reaction's priority index.
/// @param reaction The reaction to compute the index for.
/// @param reactor The enclosing reactor to search within.
/// @return Zero-based index of the reaction among its siblings.
unsigned countPrecedingReactions(ReactionOp reaction, ReactorOp reactor);

} // namespace analysis
} // namespace rflow
} // namespace mlir

#endif // RFLOW_ANALYSIS_REACTION_HPP
