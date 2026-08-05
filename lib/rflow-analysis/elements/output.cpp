/// Analysis helpers for output port elements.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#include "rflow-analysis/elements/output.hpp"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowTypes.h"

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

unsigned countOutputSources(mlir::Value outputPort, ReactorOp reactor) {
  // An output port's "sources" = reactions that write to it.
  // A reaction declares the output port in its `effects` group.
  unsigned count = 0;
  auto outputName = getValueName(outputPort);
  for (auto& op : reactor.getBody().front()) {
    auto reaction = dyn_cast<ReactionOp>(&op);
    if (!reaction)
      continue;
    if (containsName(reaction.getEffects(), outputName))
      count++;
  }
  return count;
}

} // namespace analysis
} // namespace rflow
} // namespace mlir
