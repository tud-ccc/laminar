/// Analysis helpers for output port elements.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#ifndef RFLOW_ANALYSIS_OUTPUT_HPP
#define RFLOW_ANALYSIS_OUTPUT_HPP

#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowTypes.h"

namespace mlir {
namespace rflow {
namespace analysis {

/// @brief Count how many reactions write to a given output port value.
///        Here, "sources" means source reactions for the output port. These
///        reactions declare the output port in their `effects` group.
/// @param outputPort The SSA value representing the output port.
/// @param reactor The enclosing reactor to search within.
/// @return Number of reactions that produce this output port.
unsigned countOutputSources(mlir::Value outputPort, ReactorOp reactor);

} // namespace analysis
} // namespace rflow
} // namespace mlir

#endif // RFLOW_ANALYSIS_OUTPUT_HPP
