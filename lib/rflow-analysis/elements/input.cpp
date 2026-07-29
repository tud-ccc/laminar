/// Analysis helpers for input port elements.
///
///  @file
///  @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#include "rflow-analysis/elements/input.hpp"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowTypes.h"
#include <mlir/Support/LLVM.h>

namespace mlir {
namespace rflow {
namespace analysis {

static llvm::StringRef getValueName(mlir::Value value) {
  auto blockArg = dyn_cast<mlir::BlockArgument>(value);
  if (!blockArg)
    return {};
  auto* parentOp = blockArg.getOwner()->getParentOp();
  auto reactor = dyn_cast<ReactorOp>(parentOp);
  if (!reactor)
    return {};
  unsigned argIndex = blockArg.getArgNumber();
  auto inputNames = reactor.getInputNames();
  if (argIndex < inputNames.size())
    return cast<StringAttr>(inputNames[argIndex]).getValue();
  return {};
}

static bool containsName(ArrayAttr names, llvm::StringRef name) {
  return llvm::any_of(names, [&](Attribute attr) {
    auto stringAttr = dyn_cast<StringAttr>(attr);
    return stringAttr && stringAttr.getValue() == name;
  });
}

unsigned countInputEffects(mlir::Value inputPort, ReactorOp reactor) {
  unsigned count = 0;
  auto inputName = getValueName(inputPort);
  for (auto& op : reactor.getBody().front()) {
    auto reaction = dyn_cast<ReactionOp>(&op);
    if (!reaction)
      continue;
    if (isa<InputType>(inputPort.getType()) && containsName(reaction.getSources(), inputName))
      count++;
  }
  return count;
}

unsigned countInputConnectionsOut(mlir::Value inputPort, ReactorOp reactor) {
  auto blockArg = dyn_cast<mlir::BlockArgument>(inputPort);
  if (!blockArg)
    return 0;
  unsigned inputPortIndex = blockArg.getArgNumber();
  unsigned count = 0;
  for (auto& op : reactor.getBody().front()) {
    if (auto conn = dyn_cast<ConnectOp>(&op); conn && conn.getSource() && conn.getSource().getDefiningOp())
      if (auto name_loc = mlir::dyn_cast<mlir::NameLoc>(conn.getSource().getDefiningOp()->getLoc());
          name_loc && name_loc.getName().str() == "self" &&
          static_cast<unsigned>(conn.getSourcePort()) == inputPortIndex)
        count++;
  }
  return count;
}

unsigned countInputObservers(mlir::Value inputPort, ReactorOp reactor) {
  unsigned count = 0;
  auto inputName = getValueName(inputPort);
  for (auto& op : reactor.getBody().front()) {
    auto reaction = dyn_cast<ReactionOp>(&op);
    if (!reaction)
      continue;
    if (isa<InputType>(inputPort.getType()) && containsName(reaction.getObservers(), inputName))
      count++;
  }
  return count;
}

} // namespace analysis
} // namespace rflow
} // namespace mlir
