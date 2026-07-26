//
// Created by tanneberger on 7/22/26.
//

#ifndef RFLOW_MLIR_HYPERPERIOD_HPP
#define RFLOW_MLIR_HYPERPERIOD_HPP

#include "rflow-analysis/elements/upstream.hpp"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"

#include <chrono>
#include <map>
#include <string>
#include <vector>

// ---------------------------------------------------------------------------
// Simulation data structures
//
// The HyperperiodSimulator holds a flat, reaction-level view of the entire
// reactor program (all federates).  In the reactor model of computation,
// connections are syntactic sugar for dependencies between reactions.  The
// simulator therefore models only two kinds of nodes:
//
//   SimTriggerSource — a periodic timer that activates reactions.
//   SimReaction       — a reaction that may trigger downstream reactions.
//
// Edges:
//   trigger → reaction  : zero-delay (the reaction fires in the same tag).
//   reaction → reaction : delayed    (cumulative 'after' from connections).
// ---------------------------------------------------------------------------

/// A periodic trigger source (timer) in the flattened program.
/// Timers fire at `offset_` and repeat every `period_`.  Startup, shutdown,
/// and actions are excluded from the periodic-phase simulation.
class SimTriggerSource {
public:
  std::string qualified_name;
  std::chrono::nanoseconds offset_{};
  std::chrono::nanoseconds period_{};
  std::vector<std::size_t> downstream_reactions_; ///< Zero-delay edges to reactions
};

/// A reaction in the flattened program.
/// `downstream_reactions_` holds reactions activated after this one completes,
/// with an optional delay accumulated from connection 'after' attributes.
class SimReaction {
public:
  std::string qualified_name;
  std::vector<std::pair<std::size_t, std::chrono::nanoseconds>> downstream_reactions_;
};

/// Flat, reaction-level simulation of an entire reactor program.
class HyperperiodSimulator {
private:
  std::vector<SimTriggerSource> triggers_;
  std::vector<SimReaction> reactions_;

public:
  HyperperiodSimulator() = default;

  auto add_reaction() -> std::size_t {
    reactions_.emplace_back();
    return reactions_.size() - 1;
  }
  auto add_trigger() -> std::size_t {
    triggers_.emplace_back();
    return triggers_.size() - 1;
  }

  auto trigger(std::size_t id) -> SimTriggerSource& { return triggers_[id]; }
  auto reaction(std::size_t id) -> SimReaction& { return reactions_[id]; }

  void declare_trigger_dependency(std::size_t trigger_id, std::size_t reaction_id) {
    triggers_[trigger_id].downstream_reactions_.push_back(reaction_id);
  }

  void declare_reaction_dependency(std::size_t upstream, std::size_t downstream,
                                   std::chrono::nanoseconds delay) {
    reactions_[upstream].downstream_reactions_.emplace_back(downstream, delay);
  }

  auto generate_dot_file() -> std::string;

  /// Compute the hyperperiod as the LCM of all timer periods > 0.
  auto hyperperiod() const -> std::chrono::nanoseconds;
};

// ---------------------------------------------------------------------------
// Explorer
// ---------------------------------------------------------------------------

class HyperperiodExplorer {
private:
  mlir::ModuleOp* module_;
  HyperperiodSimulator simulator_;

  /// Maps (ReactionOp, instance_path) → simulator reaction ID.
  /// The same reactor type instantiated twice produces distinct IDs.
  std::map<std::pair<mlir::Operation*, std::string>, std::size_t> reaction_ids_;

  /// Deferred input-port sources to resolve after the full hierarchy walk.
  struct DeferredPortSource {
    std::size_t reaction_id;
    std::string path;
    unsigned input_port_idx;
  };
  std::vector<DeferredPortSource> deferred_port_sources_;

  void analyze_reactor(mlir::rflow::ReactorOp reactor_op, mlir::rflow::InstanceOp instance_op, const std::string& path);

public:
  explicit HyperperiodExplorer(mlir::ModuleOp* module) noexcept : module_(module) {}

  void analyze_federate(mlir::rflow::InstanceOp instance, mlir::rflow::ReactorOp reactor_op);
  auto find_hyperperiod() -> std::chrono::nanoseconds;

  auto simulator() const -> const HyperperiodSimulator& { return simulator_; }
};

#endif // RFLOW_MLIR_HYPERPERIOD_HPP
