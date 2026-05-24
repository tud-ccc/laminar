//
// Created by tanneberger on 5/7/26.
//

#ifndef RFLOW_MLIR_FEDERATE_INSTANCE_HPP
#define RFLOW_MLIR_FEDERATE_INSTANCE_HPP

#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowTypes.h"

namespace mlir {
namespace rflow {
namespace analysis {

/// @brief Count how many reactions are triggered by a given input port value.
/// @param inputPort The SSA value representing the input port.
/// @param reactor The enclosing reactor to search within.
/// @return Number of reactions that have this input port as a trigger operand.
unsigned countInputEffects(mlir::Value inputPort, ReactorOp reactor);

/// @brief Count the number of trigger operands in a reaction.
///        Triggers are inputs, timers, actions, or builtin triggers.
/// @param reaction The reaction to analyze.
/// @return Number of trigger operands.
unsigned countTriggers(ReactionOp reaction);

/// @brief Count the number of source operands in a reaction.
///        Sources are outputs that the reaction writes to.
/// @param reaction The reaction to analyze.
/// @return Number of source operands.
unsigned countSources(ReactionOp reaction);

/// @brief Count the number of effect operands in a reaction.
///        Effects are inputs that trigger the reaction.
/// @param reaction The reaction to analyze.
/// @return Number of effect operands.
unsigned countEffects(ReactionOp reaction);

/// @brief Count how many reactions in a reactor are triggered by a given value.
/// @param value The SSA value (port, timer, action, etc.) to check.
/// @param reactor The enclosing reactor.
/// @return Number of reactions triggered by this value.
unsigned countDownstreams(mlir::Value value, ReactorOp reactor);

/// @brief Count how many connections point to a given input port index.
/// @param portIdx The input port index.
/// @param reactor The reactor type.
/// @param deployment The deployment containing the connections.
/// @return Number of upstream connections.
unsigned countUpstreams(unsigned portIdx, ReactorOp reactor,
                        DeploymentOp deployment);
/// @brief Count how many reactions write to a given output port value.
/// @param outputPort The SSA value representing the output port.
/// @param reactor The enclosing reactor to search within.
/// @return Number of reactions that have this output port as a source.
unsigned countOutputSources(mlir::Value outputPort, ReactorOp reactor);

/// @brief Count how many connect ops have a given instance's output port as source.
/// @param instanceName The name of the reactor instance.
/// @param portIdx The output port index.
/// @param deployment The deployment containing the connections.
/// @return Number of downstream connections from this output port.
unsigned countInstanceOutputConnections(llvm::StringRef instanceName,
                                        unsigned portIdx,
                                        DeploymentOp deployment);

/// @brief Count how many connect ops point to a given instance's input port.
/// @param instanceName The name of the reactor instance.
/// @param portIdx The input port index.
/// @param deployment The deployment containing the connections.
/// @return Number of upstream connections to this input port.
unsigned countInstanceInputSources(llvm::StringRef instanceName,
                                   unsigned portIdx,
                                   DeploymentOp deployment);
                                      
/// @brief Count how many reactions are triggered by a given action value.
/// @param actionVal The SSA value representing the action.
/// @param reactor The enclosing reactor to search within.
/// @return Number of reactions triggered by this action.
unsigned countActionEffects(mlir::Value actionVal, ReactorOp reactor);

/// @brief Count how many reactions can schedule a given action.
///        Sources are reactions that contain rflow.schedule ops for this action.
/// @param actionVal The SSA value representing the action.
/// @param reactor The enclosing reactor to search within.
/// @return Number of reactions that schedule this action.
unsigned countActionSources(mlir::Value actionVal, ReactorOp reactor);

/// @brief Count how many reactions observe a given action value.
///        Observers are reactions triggered by the action (same as effects).
/// @param actionVal The SSA value representing the action.
/// @param reactor The enclosing reactor to search within.
/// @return Number of reactions that observe this action.
unsigned countActionObservers(mlir::Value actionVal, ReactorOp reactor);

} // namespace analysis
} // namespace rflow
} // namespace mlir



#endif // RFLOW_MLIR_FEDERATE_INSTANCE_HPP
