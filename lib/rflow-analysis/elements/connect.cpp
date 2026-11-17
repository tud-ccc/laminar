/// Analysis helpers for connection elements.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#include "rflow-analysis/elements/connect.hpp"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowTypes.h"

#include <algorithm>
#include <map>

namespace mlir {
namespace rflow {
namespace analysis {

static llvm::StringRef getValueName(mlir::Value value) {
  if (auto blockArg = dyn_cast<mlir::BlockArgument>(value)) {
    auto* parentOp = blockArg.getOwner()->getParentOp();
    if (auto reactor = dyn_cast<ReactorOp>(parentOp)) {
      unsigned argIndex = blockArg.getArgNumber();
      auto inputNames = reactor.getInputNames();
      if (argIndex < inputNames.size())
        return cast<StringAttr>(inputNames[argIndex]).getValue();
      unsigned outputIndex = argIndex - static_cast<unsigned>(inputNames.size());
      auto outputNames = reactor.getOutputNames();
      if (outputIndex < outputNames.size())
        return cast<StringAttr>(outputNames[outputIndex]).getValue();
    }
  }
  if (auto* defOp = value.getDefiningOp()) {
    if (auto nameLoc = dyn_cast<NameLoc>(defOp->getLoc()))
      return nameLoc.getName().getValue();
  }
  return {};
}

static bool containsName(ArrayAttr names, llvm::StringRef name) {
  return llvm::any_of(names, [&](Attribute attr) {
    auto stringAttr = dyn_cast<StringAttr>(attr);
    return stringAttr && stringAttr.getValue() == name;
  });
}

unsigned countDownstreams(mlir::Value value, ReactorOp reactor) {
  unsigned count = 0;
  auto valueName = getValueName(value);
  for (auto& op : reactor.getBody().front()) {
    auto reaction = dyn_cast<ReactionOp>(&op);
    if (!reaction)
      continue;
    if (containsName(reaction.getSources(), valueName) || containsName(reaction.getObservers(), valueName) ||
        containsName(reaction.getEffects(), valueName))
      count++;
  }
  return count;
}

unsigned countUpstreams(unsigned portIdx, ReactorOp reactor, DeploymentOp deployment) {
  unsigned count = 0;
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

unsigned countInstanceOutputConnections(llvm::StringRef instanceName, unsigned portIdx, mlir::Block& container) {
  // Each connect op leaves one (bank member, channel) of the port; the
  // per-channel slot array must fit the busiest channel.
  std::map<std::pair<uint64_t, uint64_t>, unsigned> perChannel;
  unsigned most = 1; // an unconnected port keeps one slot
  for (auto& op : container) {
    if (auto conn = dyn_cast<ConnectOp>(&op))
      if (auto conn_source_defining_op = conn.getSource().getDefiningOp())
        if (auto src_name_loc = mlir::dyn_cast<mlir::NameLoc>(conn_source_defining_op->getLoc()))
          if (src_name_loc.getName().str() == instanceName && static_cast<unsigned>(conn.getSourcePort()) == portIdx) {
            auto channel = std::make_pair(conn.getSourceBankIndex().value_or(0), conn.getSourcePortIndex().value_or(0));
            most = std::max(most, ++perChannel[channel]);
          }
  }
  return most;
}

unsigned countInstanceInputSources(llvm::StringRef instanceName, unsigned portIdx, DeploymentOp deployment) {
  unsigned count = 0;
  for (auto& op : deployment.getBody().front()) {
    if (auto conn = dyn_cast<ConnectOp>(&op))
      if (auto conn_dest_defining_op = conn.getDest().getDefiningOp())
        if (auto dest_name_loc = mlir::dyn_cast<mlir::NameLoc>(conn_dest_defining_op->getLoc()))
          if (dest_name_loc.getName().str() == instanceName && static_cast<unsigned>(conn.getDestPort()) == portIdx)
            count++;
  }
  return count;
}

} // namespace analysis
} // namespace rflow
} // namespace mlir
