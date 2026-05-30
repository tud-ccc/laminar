//
// Created by tanneberger on 5/7/26.
//
#include "rflow-analysis/elements/federate_instance.hpp"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowTypes.h"

namespace mlir {
namespace rflow {
namespace analysis {

unsigned countInputEffects(mlir::Value inputPort, ReactorOp reactor)
{
    unsigned count = 0;
    for (auto &op : reactor.getBody().front()) {
        auto reaction = dyn_cast<ReactionOp>(&op);
        if (!reaction) continue;
        for (auto operand : reaction.getOperands()) {
            if (operand == inputPort && isa<InputType>(operand.getType())) {
                count++;
                break;
            }
        }
    }
    return count;
}

unsigned countTriggers(ReactionOp reaction)
{
    unsigned count = 0;
    for (auto operand : reaction.getOperands()) {
        auto type = operand.getType();
        if (isa<InputType>(type) || isa<TimerType>(type) ||
            isa<ActionType>(type) || isa<TriggerType>(type))
            count++;
    }
    return count;
}

unsigned countSources(ReactionOp reaction)
{
    unsigned count = 0;
    // Count rflow.output ops in the parent reactor that use this reaction's results
    auto reactor = reaction->getParentOfType<ReactorOp>();
    if (!reactor) return 0;

    for (auto result : reaction.getResults()) {
        for (auto* user : result.getUsers()) {
            if (isa<OutputOp>(user)) count++;
        }
    }
    // Also count rflow.schedule uses within the reaction body
    reaction.getBody().walk([&](ScheduleOp schedule) {
        count++;
    });
    return count;
}

unsigned countEffects(ReactionOp reaction)
{
    // Effects are the same as triggers in this model
    return countTriggers(reaction);
}

unsigned countDownstreams(mlir::Value value, ReactorOp reactor)
{
    unsigned count = 0;
    for (auto &op : reactor.getBody().front()) {
        auto reaction = dyn_cast<ReactionOp>(&op);
        if (!reaction) continue;
        for (auto operand : reaction.getOperands()) {
            if (operand == value) { count++; break; }
        }
    }
    return count;
}

unsigned countUpstreams(unsigned portIdx, ReactorOp reactor,
                        DeploymentOp deployment)
{
    unsigned count = 0;
    auto reactorName = reactor.getSymName();
    for (auto &op : deployment.getBody().front()) {
        auto conn = dyn_cast<ConnectOp>(&op);
        if (!conn) continue;
        // Check if this connection points to the given reactor type at portIdx
        if (static_cast<unsigned>(conn.getDestPort()) == portIdx) count++;
    }
    return count;
}

unsigned countOutputSources(mlir::Value outputPort, ReactorOp reactor)
{
    unsigned count = 0;
    for (auto &op : reactor.getBody().front()) {
        auto outputOp = dyn_cast<OutputOp>(&op);
        if (!outputOp) continue;
        if (outputOp.getPort() == outputPort) {
            // Check if the value written to this port comes from a reaction
            auto val = outputOp.getValue();
            if (val.getDefiningOp() && isa<ReactionOp>(val.getDefiningOp()))
                count++;
        }
    }
    return count;
}

unsigned countInstanceOutputConnections(llvm::StringRef instanceName,
                                        unsigned portIdx,
                                        DeploymentOp deployment)
{
    unsigned count = 0;
    for (auto &op : deployment.getBody().front()) {
        auto conn = dyn_cast<ConnectOp>(&op);
        if (!conn) continue;
        if (conn.getSourceInstance() == instanceName &&
            static_cast<unsigned>(conn.getSourcePort()) == portIdx)
            count++;
    }
    return count;
}

unsigned countInstanceInputSources(llvm::StringRef instanceName,
                                   unsigned portIdx,
                                   DeploymentOp deployment)
{
    unsigned count = 0;
    for (auto &op : deployment.getBody().front()) {
        auto conn = dyn_cast<ConnectOp>(&op);
        if (!conn) continue;
        if (conn.getDestInstance() == instanceName &&
            static_cast<unsigned>(conn.getDestPort()) == portIdx)
            count++;
    }
    return count;
}

unsigned countActionEffects(mlir::Value actionVal, ReactorOp reactor)
{
    // An action's "effects" = reactions triggered BY this action.
    // In rflow IR, that means the action appears in a reaction's `triggers` group.
    unsigned count = 0;
    for (auto &op : reactor.getBody().front()) {
        auto reaction = dyn_cast<ReactionOp>(&op);
        if (!reaction) continue;
        for (auto operand : reaction.getTriggers()) {
            if (operand == actionVal) { count++; break; }
        }
    }
    return count;
}

unsigned countActionSources(mlir::Value actionVal, ReactorOp reactor)
{
    // An action's "sources" = reactions that SCHEDULE this action.
    // In rflow IR, that means the action appears in a reaction's `sources` group.
    unsigned count = 0;
    for (auto &op : reactor.getBody().front()) {
        auto reaction = dyn_cast<ReactionOp>(&op);
        if (!reaction) continue;
        for (auto operand : reaction.getSources()) {
            if (operand == actionVal) { count++; break; }
        }
    }
    return count;

}

unsigned countActionObservers(mlir::Value actionVal, ReactorOp reactor)
{
    // Observers are reactions that are triggered by the action.
    // This is semantically equivalent to countActionEffects but
    // named according to Lingua Franca terminology.
    unsigned count = 0;
    for (auto &op : reactor.getBody().front()) {
        auto reaction = dyn_cast<ReactionOp>(&op);
        if (!reaction) continue;
        for (auto operand : reaction.getObserves()) {
            if (operand == actionVal) { count++; break; }
        }
    }
    return count;
}

} // namespace analysis
} // namespace rflow
} // namespace mlir
