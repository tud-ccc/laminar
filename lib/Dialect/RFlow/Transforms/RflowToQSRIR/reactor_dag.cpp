//
// Created by tanneberger on 7/28/26.
//

#include "rflow-mlir/Dialect/RFlow/Transforms/RflowToQSRIR/reactor_dag.hpp"
#include "llvm/Support/GraphWriter.h"

#include <algorithm>
#include <ranges>
#include <set>

auto ReactorDAG::generate_dot_file() -> std::string {
  std::string out;
  llvm::raw_string_ostream os(out);
  llvm::WriteGraph(os, this, /*ShortNames=*/false, "Program DAG");
  return out;
}

auto SSFA::generate_dot_file() -> std::string {
  std::string out;
  llvm::raw_string_ostream os(out);
  llvm::WriteGraph(os, this, /*ShortNames=*/false, "SSFA");
  return out;
}

auto ReactorDAG::simulate() -> SSFA {
  struct Event {
    std::chrono::nanoseconds time_value_;
    const ReactorDAGNode* node_;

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

  // Seed the simulation: timers fire at their static offset, startup at t=0.
  for (const auto* node : *this) {
    if (node->is_timer()) {
      auto timer_op = node->get_value<mlir::rflow::TimerOp>();
      events.push_back({std::chrono::nanoseconds{timer_op.getStaticOffset().value_or(0)}, node});
    } else if (node->is_startup()) {
      events.push_back({std::chrono::nanoseconds{0}, node});
    }
  }

  std::ranges::sort(events);

  using Batch = std::vector<const ReactorDAGNode*>;
  std::set<Batch> seen_batches;
  Batch current_batch;
  std::chrono::nanoseconds current_time{};
  std::chrono::nanoseconds prev_time{};
  SSFANode* prev_ssfa_node = nullptr;

  while (!events.empty()) {
    auto event = events.back();
    events.pop_back();
    current_time = event.time_value_;

    // Propagate to downstream nodes.
    for (auto* edge : event.node_->getEdges()) {
      events.push_back({current_time + edge->get_delay(), &edge->getTargetNode()});
    }
    // Periodic timers reschedule at their period.
    if (event.node_->is_timer()) {
      auto timer_op = event.node_->get_value<mlir::rflow::TimerOp>();
      auto period = std::chrono::nanoseconds{timer_op.getStaticPeriod().value_or(0)};
      if (period.count() > 0)
        events.push_back({current_time + period, event.node_});
    }

    std::ranges::sort(events);
    current_batch.push_back(event.node_);

    // Flush the batch once the next event is strictly later (or the queue is empty).
    bool flush = events.empty() || events.back().time_value_ > current_time;
    if (!flush)
      continue;

    // Sort for a canonical order before comparing against seen batches.
    std::ranges::sort(current_batch);

    if (seen_batches.contains(current_batch)) {
      llvm::errs() << "Hyperperiod found at t=" << current_time.count() << "ns\n";
      break;
    }

    seen_batches.insert(current_batch);
    SSFANode* ssfa_node = graph.makeNode(current_batch, current_time);
    graph.addNode(*ssfa_node);

    if (prev_ssfa_node) {
      auto delta = current_time - prev_time;
      SSFAEdge* ssfa_edge = graph.makeEdge(*ssfa_node, delta);
      graph.connect(*prev_ssfa_node, *ssfa_node, *ssfa_edge);
    }

    prev_time = current_time;
    prev_ssfa_node = ssfa_node;
    current_batch.clear();
  }

  return graph;
}
