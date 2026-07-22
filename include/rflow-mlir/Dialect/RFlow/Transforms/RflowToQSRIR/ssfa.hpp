//
// Created by tanneberger on 7/16/26.
//

#ifndef RFLOW_MLIR_SSFA_HPP
#define RFLOW_MLIR_SSFA_HPP

#include "rflow-mlir/Target/ReactorUC/elements/reaction.hpp"
#include <llvm/ADT/DirectedGraph.h>

class SSFANode {
  mlir::rflow::ReactorOp reactor_op_;
};

class SSFAEdge {
  mlir::rflow::TimeAttr time_attr_;
};

class TimeState : public llvm::DirectedGraph<SSFANode, SSFAEdge> {
private:
};



class StateSpaceFiniteAutomata {
private:
  std::vector<TimeState> time_states_;
  std::map<std::size_t, std::pair<std::size_t, mlir::rflow::TimeAttr>> transitions_;
public:
  StateSpaceFiniteAutomata() noexcept = default;
};


#endif // RFLOW_MLIR_SSFA_HPP
