/// Analysis helpers for instance elements.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#ifndef RFLOW_ANALYSIS_INSTANCE_HPP
#define RFLOW_ANALYSIS_INSTANCE_HPP

#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowTypes.h"

namespace mlir {
namespace rflow {
namespace analysis {

/// @brief Count how many reactions are contained inside this instance
/// @param instance_op The base instance
/// @param module_op The base module
/// @return Number of reactions contained recursively inside this instance
unsigned countContainedReactions(InstanceOp instance_op, const ModuleOp& module_op);

/// @brief Count how many events could be simultaneously are present
/// @param instance_op The base instance
/// @param module_op The base module
/// @return Number of reactions contained recursively inside this instance
unsigned countContainedEvents(InstanceOp instance_op, const ModuleOp& module_op);

} // namespace analysis
} // namespace rflow
} // namespace mlir

#endif // RFLOW_ANALYSIS_INSTANCE_HPP