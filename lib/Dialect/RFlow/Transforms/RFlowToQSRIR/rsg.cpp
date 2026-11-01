//
// Created by tanneberger on 7/28/26.
//

#include "rflow-mlir/Dialect/RFlow/Transforms/RFlowToQSRIR/rsg.hpp"
#include "rflow-analysis/elements/timer.hpp"
#include "llvm/Support/GraphWriter.h"

#include <algorithm>

using mlir::rflow::analysis::resolveTimerOperand;

auto ReactorStructureGraph::generate_dot_file() -> std::string {
  std::string out;
  llvm::raw_string_ostream os(out);
  llvm::WriteGraph(os, this, /*ShortNames=*/false, "Program DAG");
  return out;
}

auto ReactorStructureGraph::symbolic_execution_internal(Phase exploration_phase) -> SSFA {
  enum Source { TIMER = 0, STARTUP = 1, SHUTDOWN = 2 };
  struct Event {
    std::chrono::nanoseconds time_value_;
    const ReactorStructureNode* node_;
    Source source_;

    // Descending by time so events.back() is always the earliest event.
    auto operator<=>(const Event& other) const {
      if (auto cmp = other.time_value_ <=> time_value_; cmp != 0)
        return cmp;
      return other.node_ <=> node_;
    }
    bool operator==(const Event&) const = default;
  };

  SSFA graph;
  std::vector<Event> events;

  for (const auto* node : *this) {
    if (node->is_timer()) {
      auto timer_op = node->get_value<mlir::rflow::TimerOp>();
      const auto& inst = node->get_reactor_instance();
      const auto offset = resolveTimerOperand(timer_op.getOffset(), inst);
      events.push_back({std::chrono::nanoseconds{offset}, node, TIMER});
    } else if (node->is_startup() && exploration_phase == Phase::STARTUP_PHASE) {
      events.push_back({std::chrono::nanoseconds{0}, node, STARTUP});
    } else if (node->is_shutdown() && exploration_phase == Phase::SHUTDOWN_PHASE) {
      events.push_back({duration_periodic_phase_ + offset_periodic_phase_, node, SHUTDOWN});
    }
  }

  if (events.empty())
    return graph;

  std::ranges::sort(events);

  // The earliest event time; used by the periodic phase to record the phase offset.
  const auto execution_offset = events.front().time_value_;

  // For PERIODIC_PHASE hyperperiod detection: track the normalized event queue
  // (relative times) rather than just the current batch. The batch-repeat
  // heuristic is wrong because {T_2} at T=1s and T=2s are different system
  // states — T_1's next firing differs. The queue-repeat check correctly handles
  // delayed connections and any combination of timer periods.
  using NormalizedQueue = std::vector<std::pair<int64_t, const ReactorStructureNode*>>;
  NormalizedQueue initial_event_queue;
  bool initial_queue_captured = false;

  using Batch = std::vector<const ReactorStructureNode*>;
  Batch current_batch;
  std::chrono::nanoseconds current_time{};
  std::chrono::nanoseconds prev_time{};
  SSFANode* prev_ssfa_node = nullptr;

  // Startup-specific: once the last startup reaction fires, we keep simulating
  // until the next hyperperiod boundary so the schedule aligns with periodic.
  bool startup_done = false;
  std::chrono::nanoseconds startup_run_until{};

  while (!events.empty()) {
    auto event = events.back();
    events.pop_back();
    current_time = event.time_value_;

    if (exploration_phase == Phase::STARTUP_PHASE && startup_done && current_time >= startup_run_until) {
      break;
    }

    for (auto* edge : event.node_->getEdges())
      events.push_back({current_time + edge->get_delay(), &edge->getTargetNode(), event.source_});

    if (event.node_->is_timer()) {
      auto timer_op = event.node_->get_value<mlir::rflow::TimerOp>();
      auto period =
          std::chrono::nanoseconds{resolveTimerOperand(timer_op.getPeriod(), event.node_->get_reactor_instance())};
      if (period.count() > 0)
        events.push_back({current_time + period, event.node_, TIMER});
    }

    std::ranges::sort(events);
    if (std::ranges::find(current_batch, event.node_) == current_batch.end())
      current_batch.push_back(event.node_);

    // Accumulate events at the same timestamp into one batch before processing.
    if (!events.empty() && events.back().time_value_ == current_time) {
      continue;
    }

    std::ranges::sort(current_batch);

    if (exploration_phase == Phase::PERIODIC_PHASE) {
      NormalizedQueue normalized_queue;
      for (auto& e : events)
        normalized_queue.push_back({(e.time_value_ - current_time).count(), e.node_});
      std::ranges::sort(normalized_queue);

      if (!initial_queue_captured) {
        initial_event_queue = std::move(normalized_queue);
        initial_queue_captured = true;
      } else if (normalized_queue == initial_event_queue) {
        llvm::errs() << "Hyperperiod found at t=" << current_time.count() << "ns\n";
        graph.set_hyperperiod(current_time);
        offset_periodic_phase_ = execution_offset;
        duration_periodic_phase_ = current_time - execution_offset;
        break;
      }
    }
    SSFANode* ssfa_node = graph.makeNode(current_batch, current_time);
    graph.addNode(*ssfa_node);

    if (prev_ssfa_node) {
      SSFAEdge* ssfa_edge = graph.makeEdge(*ssfa_node, current_time - prev_time);
      graph.connect(*prev_ssfa_node, *ssfa_node, *ssfa_edge);
    }

    if (exploration_phase == Phase::STARTUP_PHASE && !startup_done) {
      bool has_pending_startup = llvm::any_of(events, [](const Event& e) { return e.node_->is_startup(); });
      if (!has_pending_startup) {
        duration_startup_ = current_time + std::chrono::nanoseconds(1);
        startup_run_until = (static_cast<long>(duration_startup_.count() / duration_periodic_phase_.count()) + 1) *
                                duration_periodic_phase_ +
                            offset_periodic_phase_;
        llvm::errs() << "Startup reactions end at t=" << duration_startup_.count()
                     << "ns, hyperperiod =" << duration_periodic_phase_.count() << "ns, "
                     << "continuing until t=" << startup_run_until.count() << "ns\n";
        startup_done = true;
      }
    } else if (exploration_phase == Phase::SHUTDOWN_PHASE) {
      bool has_pending_shutdown = llvm::any_of(events, [](const Event& e) { return e.node_->is_shutdown(); });
      if (!has_pending_shutdown) {
        llvm::errs() << "Shutdown phase ends at t=" << current_time.count() << "ns\n";
        graph.set_hyperperiod(current_time);
        break;
      }
    }

    prev_time = current_time;
    prev_ssfa_node = ssfa_node;
    current_batch.clear();
  }

  // Set the trailing sync point for the startup SSFA to startup_run_until so
  // that generate_static_schedule places the final sync node at the right
  // boundary (the start of the first full periodic hyperperiod).
  if (exploration_phase == Phase::STARTUP_PHASE && startup_done)
    graph.set_hyperperiod(startup_run_until);

  return graph;
}

auto ReactorStructureGraph::symbolic_execution_startup() -> SSFA {
  SSFA ssfa = symbolic_execution_internal(STARTUP_PHASE);

  llvm::errs() << "Duration Startup: " << duration_startup_.count() << "ns\n";
  return ssfa;
}

auto ReactorStructureGraph::symbolic_execution_periodic() -> SSFA {
  auto ssfa = symbolic_execution_internal(PERIODIC_PHASE);

  llvm::errs() << "Hyperperiod: " << duration_periodic_phase_.count() << "ns\n";
  llvm::errs() << "Offset Periodic: " << offset_periodic_phase_.count() << "ns\n";
  return ssfa;
}

auto ReactorStructureGraph::symbolic_execution_shutdown() -> SSFA {
  return symbolic_execution_internal(SHUTDOWN_PHASE);
}
