/// Implementation of the upstream connection tracing utility.
///
/// @file

#include "rflow-analysis/elements/upstream.hpp"
#include "mlir/IR/SymbolTable.h"

namespace mlir::rflow::analysis {

/// Get the block of a container (DeploymentOp or ReactorOp).
static Block* getBody(Operation* container) {
  if (auto dep = dyn_cast<DeploymentOp>(container))
    return &dep.getBody().front();
  if (auto reactor = dyn_cast<ReactorOp>(container))
    return &reactor.getBody().front();
  return nullptr;
}

void findUpstreamReactionsInternal(const ReactorInstance& reactor_instance, mlir::Value port,
                                   std::chrono::nanoseconds current_delay, mlir::ModuleOp module,
                                   std::vector<UpstreamReaction>& output);

/// Resolve a child instance and reactor from a GetPortOp's instance operand.
/// Returns nullptr pair if not resolvable.
static std::pair<InstanceOp, ReactorOp> resolveGetPortInstance(GetPortOp gp, ModuleOp module) {
  auto inst = gp.getInstance().getDefiningOp<InstanceOp>();
  if (!inst)
    return {};
  mlir::SymbolTable symbol_table(module);
  auto reactor = llvm::dyn_cast_or_null<ReactorOp>(symbol_table.lookup(inst.getReactorType()));
  return {inst, reactor};
}

/// Given a child reactor's output GetPortOp, build a child ReactorInstance and
/// return the block argument for that output port inside the child reactor.
/// Returns nullopt if anything can't be resolved.
static std::optional<std::pair<ReactorInstance, mlir::BlockArgument>>
childOutputPortArg(ReactorInstance parent_instance, GetPortOp gp, ModuleOp module) {
  auto [childInst, childReactor] = resolveGetPortInstance(gp, module);
  if (!childInst || !childReactor)
    return std::nullopt;
  unsigned num_params = childReactor.getParametertypes().size();
  unsigned num_inputs = childReactor.getInputNames().size();
  auto blockArg = childReactor.getBody().front().getArgument(num_params + num_inputs + gp.getPort());
  return std::make_pair(parent_instance.child(childInst, childReactor), blockArg);
}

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
  unsigned num_params = source_reactor_op.getParametertypes().size();
  unsigned num_inputs = source_reactor_op.getInputNames().size();
  mlir::BlockArgument sourcePort = entryBlock.getArgument(num_params + num_inputs + conn.getSourcePort());

  auto conn_delay = std::chrono::nanoseconds(conn.getAfter().value_or(0));
  // The source lives at the same hierarchy level as the current instance (siblings),
  // so build a sibling ReactorInstance rather than appending a child level.
  auto upstream_instance = reactor_instance.sibling(source_instance_op, source_reactor_op);
  findUpstreamReactionsInternal(upstream_instance, sourcePort, current_delay + conn_delay, module, output);
}

void findUpstreamReactionsInternal(const ReactorInstance& reactor_instance, mlir::Value port,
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
        for (auto [effect_index, effects] : llvm::enumerate(reaction_op.getEffects())) {
          auto reactor_port_name = llvm::dyn_cast<StringAttr>(reactor_op.getOutputNames()[port_index]);
          if (llvm::dyn_cast<StringAttr>(effects).str() == reactor_port_name) {
            output.push_back({reaction_op, current_delay, reactor_instance, effect_index});
          }
        }
      }
      if (auto conn = llvm::dyn_cast<ConnectOp>(&op)) {
        if (static_cast<int>(conn.getSourcePort()) == port_index && conn.getDest() == instance_op) {
          traceThroughConnectionSource(reactor_instance, conn, module, current_delay, output);
        }
      }

      // inner.out -> out: source is a child GetPortOp(output), dest is this output block arg.
      if (auto pf = llvm::dyn_cast<PortForwardOp>(&op)) {
        if (pf.getDest() == port) {
          if (auto childGP = pf.getSource().getDefiningOp<GetPortOp>()) {
            if (childGP.getIsoutput()) {
              if (auto maybe = childOutputPortArg(reactor_instance, childGP, module)) {
                findUpstreamReactionsInternal(maybe->first, maybe->second, current_delay, module, output);
              }
            }
          }
        }
      }
    }

  } else if (isa<mlir::rflow::InputType>(port.getType())) {
    auto port_index = reactor_op.getInputIndex(port_name);
    Operation* parent = instance_op->getParentOp();

    if (Block* body = getBody(parent)) {
      for (auto& op : *body) {
        if (auto conn = llvm::dyn_cast<ConnectOp>(&op)) {
          if (static_cast<int>(conn.getDestPort()) == port_index && conn.getDest() == instance_op) {
            traceThroughConnectionSource(reactor_instance, conn, module, current_delay, output);
          }
        }

        // A parent reaction can have a child's input port as an effect.
        // Effects on a child input are stored as "instance_name.port_name" in the
        // parent reaction's effect list, so we must build the qualified name to match.
        if (auto reaction_op = llvm::dyn_cast<mlir::rflow::ReactionOp>(&op)) {
          auto port_name_str = llvm::dyn_cast<StringAttr>(reactor_op.getInputNames()[port_index]).str();
          std::string expected_effect;
          if (auto name_loc = mlir::dyn_cast<mlir::NameLoc>(instance_op->getLoc()))
            expected_effect = name_loc.getName().str() + "." + port_name_str;
          else
            expected_effect = port_name_str;
          for (auto [effect_index, effects] : llvm::enumerate(reaction_op.getEffects())) {
            if (llvm::dyn_cast<StringAttr>(effects).str() == expected_effect) {
              // The matching reaction lives in the parent reactor context, one level up.
              if (auto parent_ctx = reactor_instance.parent_context())
                output.push_back({reaction_op, current_delay, *parent_ctx, effect_index});
            }
          }
        }

        // in -> x.in: source is a parent block arg (input), dest is a GetPortOp for our instance's input.
        if (auto pf = llvm::dyn_cast<PortForwardOp>(&op)) {
          if (auto destGP = pf.getDest().getDefiningOp<GetPortOp>()) {
            if (!destGP.getIsoutput() && destGP.getInstance().getDefiningOp<InstanceOp>() == instance_op &&
                static_cast<int>(destGP.getPort()) == port_index) {
              if (auto parentArg = dyn_cast<mlir::BlockArgument>(pf.getSource())) {
                if (auto parentCtx = reactor_instance.parent_context()) {
                  findUpstreamReactionsInternal(*parentCtx, parentArg, current_delay, module, output);
                }
              }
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
    auto src_type = src_val.getType();

    if (isa<mlir::rflow::InputType>(src_type) || isa<mlir::rflow::OutputType>(src_type)) {
      if (auto blockArg = dyn_cast<mlir::BlockArgument>(src_val)) {
        findUpstreamReactionsInternal(reactor_instance, blockArg, std::chrono::nanoseconds::zero(), module, output);
      } else if (auto childGP = src_val.getDefiningOp<GetPortOp>()) {
        // reaction(inner.out): source is a GetPortOp for a child's output port.
        if (childGP.getIsoutput()) {
          if (auto maybe = childOutputPortArg(reactor_instance, childGP, module)) {
            findUpstreamReactionsInternal(maybe->first, maybe->second, std::chrono::nanoseconds::zero(), module,
                                          output);
          }
        }
      }
    }
    // TimerType, ActionType, TriggerType (startup/shutdown) → handled separately or skipped.
  }

  return output;
}

} // namespace mlir::rflow::analysis
