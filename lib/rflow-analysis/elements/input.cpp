/// Analysis helpers for input port elements.
///
///  @file
///  @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#include "rflow-analysis/elements/input.hpp"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowTypes.h"
#include <mlir/IR/BuiltinAttributes.h>
#include <mlir/Support/LLVM.h>

namespace mlir {
namespace rflow {
namespace analysis {

static llvm::StringRef getValueName(mlir::Value value) {
  if (auto blockArg = dyn_cast<mlir::BlockArgument>(value))
    if (auto name_loc = mlir::dyn_cast<mlir::NameLoc>(blockArg.getLoc()))
      return name_loc.getName();
  return {};
}

static bool containsName(ArrayAttr names, llvm::StringRef name) {
  return llvm::any_of(names, [&](Attribute attr) {
    auto stringAttr = dyn_cast<StringAttr>(attr);
    return stringAttr && stringAttr.getValue() == name;
  });
}

unsigned countInputSources(mlir::Value inputPort, ReactorOp reactor) {
  assert(isa<InputType>(inputPort.getType()));
  unsigned count = 0;
  auto inputName = getValueName(inputPort);
  for (auto& op : reactor.getBody().front()) {
    if (auto reaction = dyn_cast<ReactionOp>(&op); reaction && containsName(reaction.getSources(), inputName))
      count++;
  }
  return count;
}

unsigned countInputConnectionsOut(mlir::Value inputPort, ReactorOp reactor) {
  assert(isa<InputType>(inputPort.getType()));
  unsigned count = 0;
  auto inputName = getValueName(inputPort);
  unsigned inputPortIndex = 0;
  for (auto [i, attr] : llvm::enumerate(reactor.getInputNames())) {
    if (auto s = dyn_cast<StringAttr>(attr); s && s == inputName) {
      inputPortIndex = i;
      break;
    }
  }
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
  assert(isa<InputType>(inputPort.getType()));
  unsigned count = 0;
  auto inputName = getValueName(inputPort);
  for (auto& op : reactor.getBody().front()) {
    if (auto reaction = dyn_cast<ReactionOp>(&op); reaction && containsName(reaction.getObservers(), inputName))
      count++;
  }
  return count;
}

} // namespace analysis
} // namespace rflow
} // namespace mlir
