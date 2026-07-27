/// Implementation of the upstream connection tracing utility.
///
/// @file

#include "rflow-analysis/elements/upstream.hpp"
#include "mlir/IR/SymbolTable.h"

#include <set>

namespace mlir::rflow::analysis {

// --- internal helpers ---

/// Split a dotted path into (parent_path, instance_name).
/// "A.B.C" → ("A.B", "C");  "A" → ("", "A").
static std::pair<std::string, std::string> splitPath(llvm::StringRef path) {
  auto pos = path.rfind('.');
  if (pos == llvm::StringRef::npos)
    return {"", path.str()};
  return {path.substr(0, pos).str(), path.substr(pos + 1).str()};
}

/// Resolve a dotted instance path to the ReactorOp that defines the type
/// of the instance at that path.
/// "federate.child" → DeploymentOp → @FederateType → @ChildType.
static ReactorOp resolveInstanceType(llvm::StringRef path, ModuleOp module) {
  if (path.empty())
    return {};

  DeploymentOp deployment;
  module.walk([&](DeploymentOp dep) { deployment = dep; });
  if (!deployment)
    return {};

  llvm::SmallVector<llvm::StringRef, 4> components;
  path.split(components, '.');

  Operation* container = deployment;
  ReactorOp result;

  for (auto component : components) {
    Block* body = nullptr;
    if (auto dep = dyn_cast<DeploymentOp>(container))
      body = &dep.getBody().front();
    else if (auto reactor = dyn_cast<ReactorOp>(container))
      body = &reactor.getBody().front();
    else
      return {};

    InstanceOp inst;
    for (auto& op : *body) {
      auto candidate = dyn_cast<InstanceOp>(&op);
      if (!candidate)
        continue;
      auto nameLoc = dyn_cast<NameLoc>(candidate.getLoc());
      if (nameLoc && nameLoc.getName() == component) {
        inst = candidate;
        break;
      }
    }
    if (!inst)
      return {};

    auto* resolved = SymbolTable::lookupSymbolIn(module, inst.getReactorTypeAttr());
    result = dyn_cast_or_null<ReactorOp>(resolved);
    if (!result)
      return {};
    container = result;
  }

  return result;
}

/// Get the block of a container (DeploymentOp or ReactorOp).
static Block* getBody(Operation* container) {
  if (auto dep = dyn_cast<DeploymentOp>(container))
    return &dep.getBody().front();
  if (auto reactor = dyn_cast<ReactorOp>(container))
    return &reactor.getBody().front();
  return nullptr;
}

void findUpstreamReactionsInternal(mlir::Value port, mlir::rflow::ReactorOp reactor_op,
                                   mlir::rflow::InstanceOp instance_op, std::chrono::nanoseconds current_delay,
                                   mlir::ModuleOp module, std::vector<UpstreamReaction>& output);

/// Resolve the source instance of a connection and recurse upstream through
/// its block argument at `port_index`. Shared by the OutputType branch
/// (following child→self output forwarding) and the InputType branch
/// (following incoming connections to this instance).
static void traceThroughConnectionSource(ConnectOp conn, ModuleOp module, unsigned port_index,
                                         std::chrono::nanoseconds current_delay,
                                         std::vector<UpstreamReaction>& output) {
  auto source_instance_op = llvm::dyn_cast<mlir::rflow::InstanceOp>(conn.getSource().getDefiningOp());
  auto source_reactor_str_type = source_instance_op.getReactorType();
  mlir::SymbolTable symbol_table(module);
  auto source_reactor_op = llvm::dyn_cast_or_null<mlir::rflow::ReactorOp>(symbol_table.lookup(source_reactor_str_type));
  llvm::errs() << "Found defining reactor!!\n";
  source_instance_op.dump();
  source_reactor_op.dump();
  // TODO: improve using methods auto port = source_reactor_op.getOutputPorts()[port_index];
  mlir::Region& bodyRegion = source_reactor_op.getRegion();
  mlir::Block& entryBlock = bodyRegion.front();
  mlir::BlockArgument inputPort = entryBlock.getArgument(port_index);
  mlir::Type portType = inputPort.getType(); // returns !rflow.input<i32>
  if (conn->hasAttr("after")) {
    llvm::errs() << "after:" << conn.getAfterAttr().getType();
    llvm::errs() << conn.getAfter() << "\n";
  }
  auto conn_delay = std::chrono::nanoseconds(conn.getAfter().value_or(0));
  findUpstreamReactionsInternal(inputPort, source_reactor_op, source_instance_op, current_delay + conn_delay, module,
                                output);
}

void findUpstreamReactionsInternal(mlir::Value port, mlir::rflow::ReactorOp reactor_op,
                                   mlir::rflow::InstanceOp instance_op, std::chrono::nanoseconds current_delay,
                                   mlir::ModuleOp module, std::vector<UpstreamReaction>& output) {

  auto port_name = mlir::dyn_cast<mlir::NameLoc>(port.getLoc()).getName().str();

  assert(isa<mlir::rflow::OutputType>(port.getType()) || isa<mlir::rflow::InputType>(port.getType()));
  if (isa<mlir::rflow::OutputType>(port.getType())) {
    auto port_index = reactor_op.getOutputIndex(port_name);
    llvm::errs() << "Is of Output Type!\n\n\n";
    for (auto& op : reactor_op.getBody().front()) {
      if (auto reaction_op = llvm::dyn_cast<mlir::rflow::ReactionOp>(&op)) {
        for (auto effects : reaction_op.getEffects()) {
          llvm::errs() << "Port Index:" << port_index << "\n";
          auto reactor_port_name = llvm::dyn_cast<StringAttr>(reactor_op.getOutputNames()[port_index]);
          if (llvm::dyn_cast<StringAttr>(effects).str() == reactor_port_name) {
            output.push_back({reaction_op, current_delay});
          }
        }
      }
      if (auto conn = llvm::dyn_cast<ConnectOp>(&op)) {
        op.dump();
        llvm::errs() << "Found Connectio Op! " << conn << "\n";
        // Check if this connection points to the given reactor type at portIdx
        if (static_cast<int>(conn.getSourcePort()) == port_index && conn.getDest() == instance_op) {
          traceThroughConnectionSource(conn, module, port_index, current_delay, output);
        }
      }
    }

  } else if (isa<mlir::rflow::InputType>(port.getType())) {
    auto port_index = reactor_op.getInputIndex(port_name);
    llvm::errs() << "Is of Input Type!\n\n\n";

    Operation* parent = instance_op->getParentOp();

    if (Block* body = getBody(parent)) {
      bool parent_is_reactor = llvm::isa<mlir::rflow::ReactorOp>(parent);
      for (auto& op : *body) {
        if (auto conn = llvm::dyn_cast<ConnectOp>(&op)) {
          op.dump();
          llvm::errs() << "Found Connectio Op! " << conn << "\n";
          // Check if this connection points to the given reactor type at portIdx
          if (static_cast<int>(conn.getDestPort()) == port_index && conn.getDest() == instance_op) {
            traceThroughConnectionSource(conn, module, port_index, current_delay, output);
          }
        }

        // This checks if a reaction is triggered by the nested
        if (auto reaction_op = llvm::dyn_cast<mlir::rflow::ReactionOp>(&op)) {
          for (auto effects : reaction_op.getEffects()) {
            llvm::errs() << "Port Index:" << port_index << "\n";
            auto reactor_port_name = llvm::dyn_cast<StringAttr>(reactor_op.getInputNames()[port_index]);
            if (llvm::dyn_cast<StringAttr>(effects).str() == reactor_port_name) {
              output.push_back({reaction_op, current_delay});
            }
          }
        }
      }
    }
  }
}

auto findUpstreamReactions(mlir::Value port, mlir::rflow::ReactorOp reactor_op, mlir::rflow::InstanceOp instance_op,
                           mlir::ModuleOp module) -> std::vector<UpstreamReaction> {
  std::vector<UpstreamReaction> output;
  findUpstreamReactionsInternal(port, reactor_op, instance_op, std::chrono::nanoseconds::zero(), module, output);
  return output;
}

} // namespace mlir::rflow::analysis
