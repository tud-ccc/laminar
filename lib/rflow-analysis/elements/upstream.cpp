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

// --- recursive implementation ---

static std::vector<UpstreamReaction> findUpstreamImpl(const PortRef& port, ModuleOp module,
                                                       std::chrono::nanoseconds acc_delay,
                                                       std::set<std::string>& visited) {
  std::string key = port.path + ":" + std::to_string(port.port_idx) + (port.is_input ? ":in" : ":out");
  if (visited.count(key))
    return {};
  visited.insert(key);

  std::vector<UpstreamReaction> result;

  if (port.is_input) {
    // Case A: input port — find what connects TO this port.
    auto [parent_path, instance_name] = splitPath(port.path);

    Operation* container;
    if (parent_path.empty()) {
      module.walk([&](DeploymentOp dep) { container = dep; });
    } else {
      container = resolveInstanceType(parent_path, module);
    }
    Block* body = container ? getBody(container) : nullptr;
    if (!body)
      return {};

    for (auto& op : *body) {
      auto conn = dyn_cast<ConnectOp>(&op);
      if (!conn)
        continue;
      if (conn.getDestInstance() != instance_name)
        continue;
      if (static_cast<unsigned>(conn.getDestPort()) != port.port_idx)
        continue;

      auto new_delay = acc_delay + std::chrono::nanoseconds(conn.getAfter().value_or(0));

      if (conn.getSourceInstance() == "self") {
        // Parent's input port is forwarded down.
        PortRef upstream{parent_path, static_cast<unsigned>(conn.getSourcePort()), true};
        auto found = findUpstreamImpl(upstream, module, new_delay, visited);
        result.insert(result.end(), found.begin(), found.end());
      } else {
        // Sibling instance's output port.
        PortRef upstream{parent_path + "." + conn.getSourceInstance().str(),
                         static_cast<unsigned>(conn.getSourcePort()), false};
        auto found = findUpstreamImpl(upstream, module, new_delay, visited);
        result.insert(result.end(), found.begin(), found.end());
      }
    }
  } else {
    // Case B: output port — find what produces this output.
    auto reactor_type = resolveInstanceType(port.path, module);
    if (!reactor_type)
      return {};

    auto output_names = reactor_type.getOutputNames();
    if (port.port_idx >= output_names.size())
      return {};
    auto port_name = cast<StringAttr>(output_names[port.port_idx]).getValue();

    // 1. Direct: reactions with this output in their effects.
    for (auto& op : reactor_type.getBody().front()) {
      auto reaction = dyn_cast<ReactionOp>(&op);
      if (reaction && containsName(reaction.getEffects(), port_name))
        result.push_back({reaction.getOperation(), port.path, acc_delay});
    }

    // 2. Forwarded: child output → self output.
    for (auto& op : reactor_type.getBody().front()) {
      auto conn = dyn_cast<ConnectOp>(&op);
      if (!conn)
        continue;
      if (conn.getDestInstance() != "self")
        continue;
      if (static_cast<unsigned>(conn.getDestPort()) != port.port_idx)
        continue;

      auto new_delay = acc_delay + std::chrono::nanoseconds(conn.getAfter().value_or(0));
      PortRef upstream{port.path + "." + conn.getSourceInstance().str(),
                       static_cast<unsigned>(conn.getSourcePort()), false};
      auto found = findUpstreamImpl(upstream, module, new_delay, visited);
      result.insert(result.end(), found.begin(), found.end());
    }
  }

  return result;
}

// --- public API ---

std::vector<UpstreamReaction> findUpstream(const PortRef& port, ModuleOp module,
                                           std::chrono::nanoseconds acc_delay) {
  std::set<std::string> visited;
  return findUpstreamImpl(port, module, acc_delay, visited);
}

} // namespace mlir::rflow::analysis
