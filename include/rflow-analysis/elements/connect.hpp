/// Analysis helpers for connection elements.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#ifndef RFLOW_ANALYSIS_CONNECT_HPP
#define RFLOW_ANALYSIS_CONNECT_HPP

#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowTypes.h"

namespace mlir {
namespace rflow {
namespace analysis {

/// @brief Count how many reactions in a reactor are activated by a given value.
/// @param value The SSA value (port, timer, action, etc.) to check.
/// @param reactor The enclosing reactor.
/// @return Number of reactions activated by this value.
unsigned countDownstreams(mlir::Value value, ReactorOp reactor);

/// @brief Count how many connections point to a given input port index.
/// @param portIdx The input port index.
/// @param reactor The reactor type.
/// @param deployment The deployment containing the connections.
/// @return Number of upstream connections.
unsigned countUpstreams(unsigned portIdx, ReactorOp reactor, DeploymentOp deployment);

/// @brief Count the outgoing connections of one channel of a given instance's
/// output port, taking the maximum over its bank members and channels. Each
/// connect op is one connection; an unconnected port counts as 1.
/// @param instanceName The name of the reactor instance.
/// @param portIdx The output port index.
/// @param container The block containing the connect ops (a reactor or
///        deployment body).
/// @return Number of connection slots each channel of this output port needs.
unsigned countInstanceOutputConnections(llvm::StringRef instanceName, unsigned portIdx, mlir::Block& container);

/// @brief Count how many connect ops point to a given instance's input port.
/// @param instanceName The name of the reactor instance.
/// @param portIdx The input port index.
/// @param deployment The deployment containing the connections.
/// @return Number of upstream connections to this input port.
unsigned countInstanceInputSources(llvm::StringRef instanceName, unsigned portIdx, DeploymentOp deployment);

} // namespace analysis
} // namespace rflow
} // namespace mlir

#endif // RFLOW_ANALYSIS_CONNECT_HPP
