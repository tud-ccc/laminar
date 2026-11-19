/// Helpers for resolving TimerOp operands through the instance hierarchy.
///
/// @file

#ifndef RFLOW_ANALYSIS_TIMER_HPP
#define RFLOW_ANALYSIS_TIMER_HPP

#include "rflow-analysis/elements/upstream.hpp"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "mlir/IR/Value.h"

#include <cstdint>

namespace mlir::rflow::analysis {

/// Resolve a TimerOp offset or period SSA value to a concrete integer.
///
/// If the value is a compile-time constant, return it directly.
/// If the value is a reactor block argument (parameter), resolve it through
/// the InstanceOp operands at the leaf of the instance hierarchy.
/// Aborts if the value cannot be resolved to a compile-time constant.
int64_t resolveTimerOperand(mlir::Value value, const ReactorInstance& instance);

/// Overload for callers that have a plain InstanceOp rather than a full
/// ReactorInstance hierarchy.
int64_t resolveTimerOperand(mlir::Value value, mlir::rflow::InstanceOp instance_op);

/// Whether a timer with this offset and period fires at logical time `time`.
/// As in LF, a period of zero fires once, at the offset.
inline bool timerFiresAt(int64_t time, int64_t offset, int64_t period) {
  if (time < offset)
    return false;
  return period == 0 ? time == offset : (time - offset) % period == 0;
}

} // namespace mlir::rflow::analysis

#endif // RFLOW_ANALYSIS_TIMER_HPP
