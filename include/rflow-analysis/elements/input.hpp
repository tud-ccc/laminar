/// Analysis helpers for input port elements.
///
///  @file
///  @author     Qunchao Huang (qunchao.huang@tu-dresden.de)

#ifndef RFLOW_ANALYSIS_INPUT_HPP
#define RFLOW_ANALYSIS_INPUT_HPP

#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowTypes.h"

namespace mlir {
namespace rflow {
namespace analysis {

/// @brief Count how many reactions are triggered by a given input port value.
/// @param inputPort The SSA value representing the input port.
/// @param reactor The enclosing reactor to search within.
/// @return Number of reactions that have this input port as a trigger operand.
unsigned countInputEffects(mlir::Value inputPort, ReactorOp reactor);

} // namespace analysis
} // namespace rflow
} // namespace mlir

#endif // RFLOW_ANALYSIS_INPUT_HPP