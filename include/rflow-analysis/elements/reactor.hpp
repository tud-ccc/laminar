/// Analysis helpers for reactor elements.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#ifndef RFLOW_ANALYSIS_REACTOR_HPP
#define RFLOW_ANALYSIS_REACTOR_HPP

#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowTypes.h"

namespace mlir {
namespace rflow {
namespace analysis {

/// @brief Count the number of instance ops directly contained in a reactor.
unsigned countInstances(ReactorOp reactor_op);

} // namespace analysis
} // namespace rflow
} // namespace mlir

#endif // RFLOW_ANALYSIS_REACTOR_HPP