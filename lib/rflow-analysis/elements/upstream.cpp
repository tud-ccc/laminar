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

void findUpstreamReactionsInternal(ReactorInstance reactor_instance, mlir::Value port,
                                   std::chrono::nanoseconds current_delay, mlir::ModuleOp module,
                                   std::vector<UpstreamReaction>& output);

/// Resolve the source instance of a connection and recurse upstream through
/// the source reactor's output port block argument.
static void traceThroughConnectionSource(ReactorInstance reactor_instance, ConnectOp conn, ModuleOp module,
                                         std::chrono::nanoseconds current_delay,
                                         std::vector<UpstreamReaction>& output) {
  auto source_instance_op = llvm::dyn_cast<mlir::rflow::InstanceOp>(conn.getSource().getDefiningOp());
  auto source_reactor_str_type = source_instance_op.getReactorType();
  mlir::SymbolTable symbol_table(module);
  auto source_reactor_op = llvm::dyn_cast_or_null<mlir::rflow::ReactorOp>(symbol_table.lookup(source_reactor_str_type));

  mlir::Region& bodyRegion = source_reactor_op.getRegion();
  mlir::Block& entryBlock = bodyRegion.front();

  // Block args are laid out as: [parameters..., inputs..., outputs...].
  // conn.getSourcePort() is the output port index of the source reactor, so
  // we must skip past parameters and inputs to reach the right block arg.
  // Using the caller's destination port_index here is wrong when the source
  // reactor has inputs (they occupy lower block arg slots).
  unsigned num_params = source_reactor_op.getParametertypes().size();
  unsigned num_inputs = source_reactor_op.getInputNames().size();
  mlir::BlockArgument sourcePort = entryBlock.getArgument(num_params + num_inputs + conn.getSourcePort());

  auto conn_delay = std::chrono::nanoseconds(conn.getAfter().value_or(0));
  // The source lives at the same hierarchy level as the current instance (siblings),
  // so build a sibling ReactorInstance rather than appending a child level.
  auto upstream_instance = reactor_instance.sibling(source_instance_op, source_reactor_op);
  findUpstreamReactionsInternal(upstream_instance, sourcePort, current_delay + conn_delay, module, output);
}

void findUpstreamReactionsInternal(ReactorInstance reactor_instance, mlir::Value port,
                                   std::chrono::nanoseconds current_delay, mlir::ModuleOp module,
                                   std::vector<UpstreamReaction>& output) {

  auto reactor_op = reactor_instance.current_reactor();
  auto instance_op = reactor_instance.current_instance();
  auto port_name = mlir::dyn_cast<mlir::NameLoc>(port.getLoc()).getName().str();

  assert(isa<mlir::rflow::OutputType>(port.getType()) || isa<mlir::rflow::InputType>(port.getType()));
  if (isa<mlir::rflow::OutputType>(port.getType())) {
    auto port_index = reactor_op.getOutputIndex(port_name);
    for (auto& op : reactor_op.getBody().front()) {
      if (auto reaction_op = llvm::dyn_cast<mlir::rflow::ReactionOp>(&op)) {
        for (auto effects : reaction_op.getEffects()) {
          auto reactor_port_name = llvm::dyn_cast<StringAttr>(reactor_op.getOutputNames()[port_index]);
          if (llvm::dyn_cast<StringAttr>(effects).str() == reactor_port_name) {
            output.push_back({reaction_op, current_delay, reactor_instance});
          }
        }
      }
      if (auto conn = llvm::dyn_cast<ConnectOp>(&op)) {
        // Check if this connection points to the given reactor type at portIdx
        if (static_cast<int>(conn.getSourcePort()) == port_index && conn.getDest() == instance_op) {
          traceThroughConnectionSource(reactor_instance, conn, module, current_delay, output);
        }
      }
    }

  } else if (isa<mlir::rflow::InputType>(port.getType())) {
    auto port_index = reactor_op.getInputIndex(port_name);
    Operation* parent = instance_op->getParentOp();

    if (Block* body = getBody(parent)) {
      for (auto& op : *body) {
        if (auto conn = llvm::dyn_cast<ConnectOp>(&op)) {
          // Check if this connection points to the given reactor type at portIdx
          if (static_cast<int>(conn.getDestPort()) == port_index && conn.getDest() == instance_op) {
            traceThroughConnectionSource(reactor_instance, conn, module, current_delay, output);
          }
        }

        // This checks if a reaction is triggered by the nested
        if (auto reaction_op = llvm::dyn_cast<mlir::rflow::ReactionOp>(&op)) {
          for (auto effects : reaction_op.getEffects()) {
            auto reactor_port_name = llvm::dyn_cast<StringAttr>(reactor_op.getInputNames()[port_index]);
            if (llvm::dyn_cast<StringAttr>(effects).str() == reactor_port_name) {
              output.push_back({reaction_op, current_delay, reactor_instance});
            }
          }
        }
      }
    }
  }
}

auto findUpstreamReactionsFromPort(ReactorInstance reactor_instance, mlir::Value port, mlir::ModuleOp module)
    -> std::vector<UpstreamReaction> {
  std::vector<UpstreamReaction> output;
  findUpstreamReactionsInternal(reactor_instance, port, std::chrono::nanoseconds::zero(), module, output);
  return output;
}

auto findUpstreamReactionsFromReaction(ReactorInstance reactor_instance, mlir::rflow::ReactionOp reaction_op,
                                       mlir::ModuleOp module) -> std::vector<UpstreamReaction> {
  auto sources = reaction_op.getSources();
  auto source_types = reaction_op.getSourcetypes();
  std::vector<UpstreamReaction> output;

  for (auto [src_attr, src_val] : llvm::zip(sources, source_types)) {
    // auto src_name = cast<StringAttr>(src_attr).getValue();
    auto src_type = src_val.getType();

    if (isa<mlir::rflow::TimerType>(src_type)) {
      // auto it = timer_ids.find(src_name.str());
      // if (it != timer_ids.end())
      //   simulator_.declare_trigger_dependency(it->second, id);
    } else if (isa<mlir::rflow::InputType>(src_type)) {
      if (auto blockArg = dyn_cast<mlir::BlockArgument>(src_val)) {
        auto reactor_instance_copy = reactor_instance;
        llvm::errs() << reactor_instance_copy.to_string() << "\n";
        rflow::analysis::findUpstreamReactionsInternal(reactor_instance_copy, blockArg,
                                                       std::chrono::nanoseconds::zero(), module, output);
      }
    } else if (isa<mlir::rflow::OutputType>(src_type)) {
      if (auto blockArg = dyn_cast<mlir::BlockArgument>(src_val)) {
        auto reactor_instance_copy = reactor_instance;
        llvm::errs() << reactor_instance_copy.to_string() << "\n";
        rflow::analysis::findUpstreamReactionsInternal(reactor_instance_copy, blockArg,
                                                       std::chrono::nanoseconds::zero(), module, output);
      }
    }
    // ActionType, TriggerType (startup/shutdown) → skip.
  }

  return output;
}

} // namespace mlir::rflow::analysis
