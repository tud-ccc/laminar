//
// Created by tanneberger on 7/22/26.
//

#include "rflow-mlir/Dialect/RFlow/Transforms/RflowToQSRIR/hyperperiod.hpp"

#include "mlir/IR/SymbolTable.h"
#include "llvm/ADT/TypeSwitch.h"

#include <limits>
#include <numeric>

using namespace mlir;

// ---------------------------------------------------------------------------
// HyperperiodSimulator
// ---------------------------------------------------------------------------

auto HyperperiodSimulator::generate_dot_file() -> std::string {
  std::string out;
  llvm::errs() << "HyperperiodSimulator::generate_dot_file()\n";
  llvm::errs() << std::to_string(triggers_.size()) << "\n";
  llvm::errs() << std::to_string(reactions_.size()) << "\n";
  for (auto trigger : triggers_) {
    for (auto downstream : trigger.downstream_reactions_) {
      out += trigger.qualified_name + " -> " + reactions_.at(downstream).qualified_name + "\n";
    }
  }

  for (auto reaction : reactions_) {
    for (auto downstream : reaction.downstream_reactions_) {
      out += reaction.qualified_name + " -> " + reactions_.at(downstream.first).qualified_name + "\n";
    }
  }

  return out;
}

auto HyperperiodSimulator::hyperperiod() const -> std::chrono::nanoseconds {
  std::chrono::nanoseconds result(0);
  for (const auto& t : triggers_) {
    if (t.period_.count() <= 0)
      continue;
    if (result.count() == 0) {
      result = t.period_;
    } else {
      auto a = result.count();
      auto b = t.period_.count();
      auto g = std::gcd(a, b);
      if (a / g > std::numeric_limits<int64_t>::max() / b)
        return {}; // overflow
      result = std::chrono::nanoseconds((a / g) * b);
    }
  }
  return result;
}

void HyperperiodExplorer::analyze_reactor(mlir::rflow::ReactorOp reactor_op, mlir::rflow::InstanceOp instance_op,
                                          const std::string& path) {
  // Per-reactor map: timer name → trigger ID (for trigger→reaction edges).
  std::map<std::string, std::size_t> timer_ids;

  // First pass: collect timers so we can wire trigger→reaction edges
  // during reaction processing.
  for (auto& op : reactor_op.getBody().front()) {
    if (auto timer = dyn_cast<mlir::rflow::TimerOp>(&op)) {
      auto name = cast<NameLoc>(timer.getLoc()).getName().str();
      auto id = simulator_.add_trigger();
      simulator_.trigger(id).qualified_name = path + "." + name;
      simulator_.trigger(id).offset_ = std::chrono::nanoseconds(timer.getStaticOffset().value());
      simulator_.trigger(id).period_ = std::chrono::nanoseconds(timer.getStaticPeriod().value());
      timer_ids[name] = id;
    }
  }

  // Main sweep.
  unsigned reaction_index = 0;
  for (auto& op : reactor_op.getBody().front()) {
    llvm::TypeSwitch<mlir::Operation*>(&op)
        .Case<mlir::rflow::TimerOp>([&](auto) {
          // Already handled in the first pass.
        })
        .Case<mlir::rflow::StartupOp>([&](auto) {
          // Skipped — startup is handled in a separate phase.
        })
        .Case<mlir::rflow::ShutdownOp>([&](auto) {
          // Skipped — shutdown is handled in a separate phase.
        })
        .Case<mlir::rflow::ActionOp>(
            [&](auto action) { action.emitWarning("actions are ignored in hyperperiod analysis"); })
        .Case<mlir::rflow::ReactionOp>([&](auto reaction) {
          auto name = reaction.getSymName().value_or("").str();
          if (name.empty()) {
            name = "r" + std::to_string(reaction_index);
          }
          reaction_index++;

          auto id = simulator_.add_reaction();
          simulator_.reaction(id).qualified_name = path + "." + name;
          reaction_ids_[{reaction.getOperation(), path}] = id;

          // Wire trigger→reaction edges and defer input-port sources.
          auto sources = reaction.getSources();
          auto sourcetypes = reaction.getSourcetypes();
          for (auto [src_attr, src_val] : llvm::zip(sources, sourcetypes)) {
            auto src_name = cast<StringAttr>(src_attr).getValue();
            auto src_type = src_val.getType();

            if (isa<mlir::rflow::TimerType>(src_type)) {
              auto it = timer_ids.find(src_name.str());
              if (it != timer_ids.end())
                simulator_.declare_trigger_dependency(it->second, id);
            } else if (isa<mlir::rflow::InputType>(src_type)) {
              if (auto blockArg = dyn_cast<mlir::BlockArgument>(src_val)) {

                llvm::errs() << "Find Upstreams";
                std::vector<rflow::analysis::UpstreamReaction> output =
                    rflow::analysis::findUpstreamReactions(blockArg, reactor_op, instance_op, *module_);
                llvm::errs() << "Number of Upsteams: " << output.size() << "\n";
                for (auto upstream : output) {
                  llvm::errs() << "Found Upstream Reaction with delay:" << upstream.total_delay.count() << "\n";
                  upstream.reaction_op->dump();
                }
              }
            } else if (isa<mlir::rflow::OutputType>(src_type)) {
              if (auto blockArg = dyn_cast<mlir::BlockArgument>(src_val)) {
              }
            }
            // ActionType, TriggerType (startup/shutdown) → skip.
          }
        })
        .Case<mlir::rflow::InstanceOp>([&](auto inst) {
          auto child_name = cast<NameLoc>(inst.getLoc()).getName().str();
          auto child_path = path + "." + child_name;

          auto* resolved = mlir::SymbolTable::lookupSymbolIn(*module_, inst.getReactorTypeAttr());
          if (auto child_reactor = dyn_cast_or_null<mlir::rflow::ReactorOp>(resolved))
            analyze_reactor(child_reactor, inst, child_path);
          else
            inst.emitError("cannot resolve reactor type '") << inst.getReactorType() << "'";
        })
        .Case<mlir::rflow::ConnectOp>([&](auto) {
          // Connections are resolved later via upstream tracing.
        })
        .Default([&](auto) {});
  }
}

void HyperperiodExplorer::analyze_federate(mlir::rflow::InstanceOp instance, mlir::rflow::ReactorOp reactor_op) {
  auto name = cast<NameLoc>(instance.getLoc()).getName().str();
  analyze_reactor(reactor_op, instance, name);
}

// ---------------------------------------------------------------------------
// Entry point
// ---------------------------------------------------------------------------

auto HyperperiodExplorer::find_hyperperiod() -> std::chrono::nanoseconds {
  module_->walk([&](mlir::rflow::DeploymentOp deployment_op) {
    for (auto& op : deployment_op.getBody().front()) {
      if (auto instance_op = dyn_cast<mlir::rflow::InstanceOp>(&op)) {
        auto* resolved = mlir::SymbolTable::lookupSymbolIn(*module_, instance_op.getReactorTypeAttr());
        if (auto reactor_op = dyn_cast_or_null<mlir::rflow::ReactorOp>(resolved))
          analyze_federate(instance_op, reactor_op);
      }
    }
  });

  llvm::errs() << "Hyperperiod:" << simulator_.generate_dot_file();
  return simulator_.hyperperiod();
}
