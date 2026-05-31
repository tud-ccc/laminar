/// Analysis helpers for connection elements.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#include "rflow-analysis/elements/connect.hpp"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowTypes.h"

namespace mlir {
namespace rflow {
namespace analysis {

unsigned countDownstreams(mlir::Value value, ReactorOp reactor) {
  unsigned count = 0;
  for (auto& op : reactor.getBody().front()) {
    auto reaction = dyn_cast<ReactionOp>(&op);
    if (!reaction)
      continue;
    for (auto operand : reaction.getOperands()) {
      if (operand == value) {
        count++;
        break;
      }
    }
  }
  return count;
}

unsigned countUpstreams(unsigned portIdx, ReactorOp reactor, DeploymentOp deployment) {
  unsigned count = 0;
  auto reactorName = reactor.getSymName();
  for (auto& op : deployment.getBody().front()) {
    auto conn = dyn_cast<ConnectOp>(&op);
    if (!conn)
      continue;
    // Check if this connection points to the given reactor type at portIdx
    if (static_cast<unsigned>(conn.getDestPort()) == portIdx)
      count++;
  }
  return count;
}

unsigned countInstanceOutputConnections(llvm::StringRef instanceName, unsigned portIdx, DeploymentOp deployment) {
  unsigned count = 0;
  for (auto& op : deployment.getBody().front()) {
    auto conn = dyn_cast<ConnectOp>(&op);
    if (!conn)
      continue;
    if (conn.getSourceInstance() == instanceName && static_cast<unsigned>(conn.getSourcePort()) == portIdx)
      count++;
  }
  return count;
}

unsigned countInstanceInputSources(llvm::StringRef instanceName, unsigned portIdx, DeploymentOp deployment) {
  unsigned count = 0;
  for (auto& op : deployment.getBody().front()) {
    auto conn = dyn_cast<ConnectOp>(&op);
    if (!conn)
      continue;
    if (conn.getDestInstance() == instanceName && static_cast<unsigned>(conn.getDestPort()) == portIdx)
      count++;
  }
  return count;
}

} // namespace analysis
} // namespace rflow
} // namespace mlir