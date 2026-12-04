//
// Created by tanneberger on 11/20/26.
//

#ifndef RFLOW_MLIR_SCHEDULER_HPP
#define RFLOW_MLIR_SCHEDULER_HPP
#include "rfg.hpp"

class RFGScheduler {
public:
  virtual ~RFGScheduler() = default;
  virtual void schedule_rfg(ReactionFiringGraph& graph) const = 0;
};

class GreedyScheduler : public RFGScheduler {
private:
  std::size_t num_cores_ = 1;

public:
  GreedyScheduler(std::size_t num_cores)
      : RFGScheduler()
      , num_cores_(num_cores) {}

  void schedule_rfg(ReactionFiringGraph& graph) const override;
};

class LoadFillingScheduler : public RFGScheduler {
private:
  std::size_t max_cores_ = 1;

public:
  LoadFillingScheduler(std::size_t max_cores)
      : RFGScheduler()
      , max_cores_(max_cores) {}
  void schedule_rfg(ReactionFiringGraph& graph) const override;
};

#endif // RFLOW_MLIR_SCHEDULER_HPP
