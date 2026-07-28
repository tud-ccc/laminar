//
// Created by tanneberger on 7/16/26.
//

#ifndef RFLOW_MLIR_SSFA_HPP
#define RFLOW_MLIR_SSFA_HPP

#include "rflow-analysis/elements/upstream.hpp"
#include "rflow-mlir/Target/ReactorUC/elements/reaction.hpp"

#include <variant>
#include <llvm/ADT/DirectedGraph.h>

using ReactorInstance = mlir::rflow::analysis::ReactorInstance;

class SSFANode;
class SSFAEdge;

class SSFANode : public llvm::DGNode<SSFANode, SSFAEdge> {
private:
  using ValueType =
      std::variant<mlir::rflow::ReactionOp, mlir::rflow::TimerOp, mlir::rflow::StartupOp, mlir::rflow::ShutdownOp>;
  ReactorInstance reactor_instance_;
  ValueType contained_;

public:
  explicit SSFANode(const ReactorInstance& reactor_instance, const mlir::rflow::ReactionOp reaction_op) noexcept
      : reactor_instance_(reactor_instance)
      , contained_(reaction_op) {};

  explicit SSFANode(const ReactorInstance& reactor_instance, const mlir::rflow::TimerOp timer_op) noexcept
      : reactor_instance_(reactor_instance)
      , contained_(timer_op) {};

  explicit SSFANode(const ReactorInstance& reactor_instance, const mlir::rflow::StartupOp startup_op) noexcept
      : reactor_instance_(reactor_instance)
      , contained_(startup_op) {};

  explicit SSFANode(const ReactorInstance& reactor_instance, const mlir::rflow::ShutdownOp shutdown_op) noexcept
      : reactor_instance_(reactor_instance)
      , contained_(shutdown_op) {};

  auto is_reaction() const noexcept -> bool { return contained_.index() == 0; }
  auto is_timer() const noexcept -> bool { return contained_.index() == 1; }
  auto is_startup() const noexcept -> bool { return contained_.index() == 2; }
  auto is_shutdown() const noexcept -> bool { return contained_.index() == 3; }
  auto get_reactor_instance() const noexcept -> const ReactorInstance& { return reactor_instance_; }
  auto get_value() const noexcept -> const ValueType& { return contained_; }

  // auto operator==(const SSFANode& a) const noexcept -> bool {
  //   return reactor_instance_ == a.reactor_instance_ && contained_ == a.contained_;
  // }
};

class SSFAEdge : public llvm::DGEdge<SSFANode, SSFAEdge> {
private:
  std::chrono::nanoseconds time_delay_ = std::chrono::nanoseconds::zero();

public:
  explicit SSFAEdge(SSFANode& TargetNode)
      : DGEdge<SSFANode, SSFAEdge>(TargetNode) {}
  void set_delay(std::chrono::nanoseconds delay) { time_delay_ = delay; }
};

class ProgramDAG : public llvm::DirectedGraph<SSFANode, SSFAEdge> {
private:
public:
  auto generate_dot_file() -> std::string;
};

class StateSpaceFiniteAutomata {
private:
public:
  StateSpaceFiniteAutomata() noexcept = default;
};

#endif // RFLOW_MLIR_SSFA_HPP
