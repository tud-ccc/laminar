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

/// Check whether a name appears in an ArrayAttr of StringAttrs.
static bool containsName(ArrayAttr names, llvm::StringRef name) {
  return llvm::any_of(names, [&](Attribute attr) {
    auto sa = dyn_cast<StringAttr>(attr);
    return sa && sa.getValue() == name;
  });
}

/// Compute the number of parameter block arguments that precede the input
/// ports in a reactor's entry block.
/// Block argument layout: [parameters... , inputs..., outputs...].
static unsigned numParameterArgs(ReactorOp reactor_type) {
  auto& block = reactor_type.getBody().front();
  auto ft = cast<FunctionType>(reactor_type.getFunctionType());
  unsigned portArgs = static_cast<unsigned>(ft.getNumInputs() + ft.getNumResults());
  return block.getNumArguments() > portArgs ? block.getNumArguments() - portArgs : 0;
}

// --- recursive implementation ---

struct PortRef {
  std::string path;
  unsigned port_idx;
  bool is_input;
};

std::vector<UpstreamReaction> findUpstreamReactionsUpward(mlir::Value port, mlir::rflow::ReactorOp reactor_type,
                                                          mlir::rflow::InstanceOp instance_op, mlir::ModuleOp module) {}

std::vector<UpstreamReaction> findUpstreamReactionsDownward(mlir::Value port, mlir::rflow::ReactorOp reactor_type,
                                                            mlir::rflow::InstanceOp instance_op,
                                                            mlir::ModuleOp module) {}

// --- public API ---

void findUpstreamReactions(mlir::Value port, mlir::rflow::ReactorOp reactor_op, mlir::rflow::InstanceOp instance_op,
                           mlir::ModuleOp module, std::vector<UpstreamReaction>& output) {

  auto port_name = mlir::dyn_cast<mlir::NameLoc>(port.getLoc()).getName().str();

  if (isa<mlir::rflow::OutputType>(port.getType())) {

    auto port_index = reactor_op.getOutputIndex(port_name);
    llvm::errs() << "Is of Output Type!\n\n\n";
    for (auto& op : reactor_op.getBody().front()) {
      if (llvm::isa<mlir::rflow::ReactionOp>(op)) {
        auto reaction_op = llvm::dyn_cast<mlir::rflow::ReactionOp>(op);
        for (auto effects : reaction_op.getEffects()) {
          llvm::errs() << "Port Index:" << port_index << "\n";
          auto reactor_port_name = llvm::dyn_cast<StringAttr>(reactor_op.getOutputNames()[port_index]);
          if (llvm::dyn_cast<StringAttr>(effects).str() == reactor_port_name) {
            output.push_back({reaction_op, std::chrono::nanoseconds::zero()});
          }
        }
      }
      if (llvm::isa<mlir::rflow::ConnectOp>(op)) {
        op.dump();
        auto conn = llvm::dyn_cast<ConnectOp>(&op);
        llvm::errs() << "Found Connectio Op! " << conn << "\n";
        // Check if this connection points to the given reactor type at portIdx
        if (static_cast<int>(conn.getSourcePort()) == port_index && conn.getDest() == instance_op) {
          auto destination_instance_op = llvm::dyn_cast<mlir::rflow::InstanceOp>(conn.getSource().getDefiningOp());
          auto destination_reactor_str_type = destination_instance_op.getReactorType();
          mlir::SymbolTable symbol_table(module);
          auto destination_reactor_op =
              llvm::dyn_cast_or_null<mlir::rflow::ReactorOp>(symbol_table.lookup(destination_reactor_str_type));
          llvm::errs() << "Found defining reactor!!\n";
          destination_instance_op.dump();
          destination_reactor_op.dump();
          // TODO: improve using methods auto port = destination_reactor_op.getOutputPorts()[port_index];
          mlir::Region& bodyRegion = destination_reactor_op.getRegion();
          mlir::Block& entryBlock = bodyRegion.front();
          mlir::BlockArgument inputPort = entryBlock.getArgument(port_index);
          mlir::Type portType = inputPort.getType(); // returns !rflow.input<i32>
          findUpstreamReactions(inputPort, destination_reactor_op, destination_instance_op, module, output);
        }
      }
    }

  } else if (isa<mlir::rflow::InputType>(port.getType())) {
    auto port_index = reactor_op.getInputIndex(port_name);
    llvm::errs() << "Is of Input Type!\n\n\n";
    if (llvm::isa<mlir::rflow::ReactorOp>(instance_op->getParentOp())) {

      llvm::errs() << "Parent is a Reactor!\n\n\n";
      auto parent_reactor_op = llvm::dyn_cast<mlir::rflow::ReactorOp>(instance_op->getParentOp());
      std::vector<UpstreamReaction> result;

      for (auto& op : parent_reactor_op.getBody().front()) {
        if (llvm::isa<mlir::rflow::ConnectOp>(op)) {
          op.dump();
          auto conn = llvm::dyn_cast<ConnectOp>(&op);
          llvm::errs() << "Found Connectio Op! " << conn << "\n";
          // Check if this connection points to the given reactor type at portIdx
          if (static_cast<int>(conn.getDestPort()) == port_index && conn.getDest() == instance_op) {
            auto destination_instance_op = llvm::dyn_cast<mlir::rflow::InstanceOp>(conn.getSource().getDefiningOp());
            auto destination_reactor_str_type = destination_instance_op.getReactorType();
            mlir::SymbolTable symbol_table(module);
            auto destination_reactor_op =
                llvm::dyn_cast_or_null<mlir::rflow::ReactorOp>(symbol_table.lookup(destination_reactor_str_type));
            llvm::errs() << "Found defining reactor!!\n";
            destination_instance_op.dump();
            destination_reactor_op.dump();
            // TODO: improve using methods auto port = destination_reactor_op.getOutputPorts()[port_index];
            mlir::Region& bodyRegion = destination_reactor_op.getRegion();
            mlir::Block& entryBlock = bodyRegion.front();
            mlir::BlockArgument inputPort = entryBlock.getArgument(port_index);
            mlir::Type portType = inputPort.getType(); // returns !rflow.input<i32>
            findUpstreamReactions(inputPort, destination_reactor_op, destination_instance_op, module, output);
          }
        }
        if (llvm::isa<mlir::rflow::ReactionOp>(op)) {
          auto reaction_op = llvm::dyn_cast<mlir::rflow::ReactionOp>(op);
          for (auto effects : reaction_op.getEffects()) {
            llvm::errs() << "Port Index:" << port_index << "\n";
            auto reactor_port_name = llvm::dyn_cast<StringAttr>(reactor_op.getInputNames()[port_index]);
            if (llvm::dyn_cast<StringAttr>(effects).str() == reactor_port_name) {
              output.push_back({reaction_op, std::chrono::nanoseconds::zero()});
            }
          }
        }
      }

      for (auto op : port.getUsers()) {
        if (llvm::isa<mlir::rflow::ReactionOp>(op)) {
          llvm::errs() << "Found reaction triggered by this port\n";
          result.push_back({op, std::chrono::nanoseconds::zero()});
        }
      }
    } else if (llvm::isa<mlir::rflow::DeploymentOp>(instance_op->getParentOp())) {
      llvm::errs() << "Parent is a Deployment!\n\n\n";
      auto parent_deployment_op = llvm::dyn_cast<mlir::rflow::DeploymentOp>(instance_op->getParentOp());
      for (auto& op : parent_deployment_op.getBody().front()) {
        if (llvm::isa<mlir::rflow::ConnectOp>(op)) {
          auto conn = llvm::dyn_cast<ConnectOp>(&op);
          if (static_cast<int>(conn.getDestPort()) == port_index && conn.getDest() == instance_op) {
            auto destination_instance_op = llvm::dyn_cast<mlir::rflow::InstanceOp>(conn.getSource().getDefiningOp());
            auto destination_reactor_str_type = destination_instance_op.getReactorType();
            mlir::SymbolTable symbol_table(module);
            auto destination_reactor_op =
                llvm::dyn_cast_or_null<mlir::rflow::ReactorOp>(symbol_table.lookup(destination_reactor_str_type));
            llvm::errs() << "Found defining reactor!!\n";
            destination_instance_op.dump();
            destination_reactor_op.dump();
            // TODO: improve using methods auto port = destination_reactor_op.getOutputPorts()[port_index];
            mlir::Region& bodyRegion = destination_reactor_op.getRegion();
            mlir::Block& entryBlock = bodyRegion.front();
            mlir::BlockArgument inputPort = entryBlock.getArgument(port_index);
            mlir::Type portType = inputPort.getType(); // returns !rflow.input<i32>
            findUpstreamReactions(inputPort, destination_reactor_op, destination_instance_op, module, output);
          }
        }
      }
    } else {
      llvm::errs() << "Parent is Neither!\n\n\n";
    }
  } else {
    llvm::errs() << "WTF!\n\n\n";
  }
}

} // namespace mlir::rflow::analysis
