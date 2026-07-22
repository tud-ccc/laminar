//
// Created by tanneberger on 7/22/26.
//

#ifndef RFLOW_MLIR_HYPERPERIOD_HPP
#define RFLOW_MLIR_HYPERPERIOD_HPP

#include "rflow-mlir/Target/ReactorUC/elements/reaction.hpp"

#include <llvm/IR/Module.h>

/**
 * @brief A timer is translated into this class, it saves the offset, its period and which reactions are triggered by it
 */
class SimTriggerSource {
public:
  std::chrono::nanoseconds offset_;
  std::chrono::nanoseconds period_;
  std::vector<std::size_t> downstream_reactions_;
};
/**
 * @brief Reactions are translated into this, it saves all the downstream reactions, and with what delay they are reached.
 */
class SimReaction {
public:
  std::vector<std::pair<std::size_t, std::chrono::nanoseconds>> downstream_reactions_;
};


class HyperperiodSimulator {
private:
  std::vector<SimTriggerSource> triggers_;
  std::vector<SimReaction> reactions_;
  std::size_t current_id_ = 0;
public:
  HyperperiodSimulator() = default;

  auto get_current_id() -> std::size_t { return current_id_; }
  auto add_reaction() -> std::size_t {
    reactions_.emplace_back();
    return current_id_++;
  }
  auto add_trigger() -> std::size_t {
    triggers_.emplace_back();
    return current_id_++;
  }
  void declare_reaction_dependency(std::size_t upstream, std::size_t downstream, std::chrono::nanoseconds delay) {
    reactions_[upstream].downstream_reactions_.emplace_back(downstream, delay);
  }
  void declare_trigger_dependency(std::size_t upstream, std::size_t downstream, std::chrono::nanoseconds delay) {
    triggers_[upstream].downstream_reactions_.emplace_back(downstream);
  }
};

class StateInTime {
  std::vector<mlir::rflow::ReactionOp> reactions_;
};

class HyperperiodExplorer {
private:
  llvm::Module module_;
  std::vector<StateInTime> time_states_;
  std::map<std::size_t, std::pair<std::size_t, mlir::rflow::TimeAttr>> transitions_;
  HyperperiodSimulator simulator_;
public:
  HyperperiodExplorer(llvm::Module module) noexcept : module_(module) {};


  void analyze_federate(mlir::rflow::InstanceOp instance, mlir::rflow::ReactorOp reactor_op);
  void find_hyperperiod();
};

#endif // RFLOW_MLIR_HYPERPERIOD_HPP
