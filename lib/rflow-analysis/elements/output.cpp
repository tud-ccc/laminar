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
    return {};
  unsigned outputIndex = argIndex - static_cast<unsigned>(inputNames.size());
  auto outputNames = reactor.getOutputNames();
  if (outputIndex < outputNames.size())
    return cast<StringAttr>(outputNames[outputIndex]).getValue();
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
  // This is a component-level source relation, not the reaction's `sources`
  // operand group.
  // In the store-to-port model, a reaction declares the output port in its
  // `effects` group and writes it with rflow.store inside the body.
  unsigned count = 0;
  auto outputName = getValueName(outputPort);
  for (auto& op : reactor.getBody().front()) {
    auto reaction = dyn_cast<ReactionOp>(&op);
    if (!reaction)
      continue;
    if (containsName(reaction.getSources(), outputName))
      count++;
  }
  return count;
}

} // namespace analysis
} // namespace rflow
} // namespace mlir
