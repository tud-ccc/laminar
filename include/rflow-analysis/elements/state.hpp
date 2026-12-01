/// Analysis helpers for the state struct of a reactor in the static flow.
///
/// @file

#ifndef RFLOW_ANALYSIS_STATE_HPP
#define RFLOW_ANALYSIS_STATE_HPP

#include "rflow-analysis/elements/upstream.hpp"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"

#include "mlir/IR/BuiltinAttributeInterfaces.h"
#include "mlir/IR/Value.h"

#include <optional>
#include <string>
#include <vector>

namespace mlir::rflow::analysis {

/// One field of the struct that holds a reactor's parameters and states.
struct StateField {
  std::string name;
  mlir::Type type;
  /// The value the field starts with: the reactor's block argument for a
  /// parameter, the initializer for a state.
  mlir::Value init;
  /// Whether the initial value is passed to the alloc function. Only integer
  /// and float fields are; the others start zeroed.
  bool passed;
};

/// The fields of a reactor's struct: its parameters, then its states, in order.
/// Both the reaction-body C and the QSRIR call of the alloc function use this
/// list, so the alloc arguments match on both sides.
auto stateFields(ReactorOp reactor_op) -> std::vector<StateField>;

/// The constant `value` has in one instance: a constant, or a parameter whose
/// value is given at instantiation, followed up through the hierarchy.
auto resolveConstant(mlir::Value value, const ReactorInstance& instance) -> std::optional<mlir::TypedAttr>;

} // namespace mlir::rflow::analysis

#endif // RFLOW_ANALYSIS_STATE_HPP
