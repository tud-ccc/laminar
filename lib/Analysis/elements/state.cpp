#include "laminar/Analysis/elements/state.hpp"

#include "mlir/IR/BuiltinAttributes.h"
#include "mlir/IR/BuiltinTypes.h"
#include "mlir/IR/Matchers.h"

namespace mlir::rflow::analysis {

auto stateFields(ReactorOp reactor_op) -> std::vector<StateField> {
  std::vector<StateField> fields;
  auto is_passed = [](mlir::Type type) { return mlir::isa<mlir::IntegerType, mlir::FloatType>(type); };

  // Parameters are the first arguments of the reactor's body block.
  auto& body = reactor_op.getBody().front();
  auto names = reactor_op.getParameterNames();
  auto types = reactor_op.getParametertypes();
  for (auto [index, name_type] : llvm::enumerate(llvm::zip(names, types))) {
    auto [name_attr, type_attr] = name_type;
    auto type = mlir::cast<mlir::TypeAttr>(type_attr).getValue();
    mlir::Value init = index < body.getNumArguments() ? body.getArgument(index) : mlir::Value();
    fields.push_back({mlir::cast<mlir::StringAttr>(name_attr).str(), type, init, init && is_passed(type)});
  }

  for (auto state : body.getOps<StateOp>()) {
    std::string name = "state";
    if (auto name_loc = mlir::dyn_cast<mlir::NameLoc>(state.getLoc()))
      name = name_loc.getName().str();
    auto type = state.getResult().getType();
    fields.push_back({name, type, state.getInitValue(), is_passed(type)});
  }
  return fields;
}

namespace {

auto resolveIn(mlir::Value value, const std::optional<ReactorInstance>& instance) -> std::optional<mlir::TypedAttr> {
  mlir::Attribute attr;
  if (mlir::matchPattern(value, mlir::m_Constant(&attr)))
    if (auto typed = mlir::dyn_cast<mlir::TypedAttr>(attr))
      return typed;

  // A parameter: its value is the matching argument of the instance, which
  // belongs to the parent reactor and may itself be one of its parameters.
  auto block_arg = mlir::dyn_cast<mlir::BlockArgument>(value);
  if (!block_arg || !instance)
    return std::nullopt;
  auto instance_args = instance->current_instance().getArguments();
  if (block_arg.getArgNumber() >= instance_args.size())
    return std::nullopt;
  return resolveIn(instance_args[block_arg.getArgNumber()], instance->parent_context());
}

} // namespace

auto resolveConstant(mlir::Value value, const ReactorInstance& instance) -> std::optional<mlir::TypedAttr> {
  return resolveIn(value, instance);
}

} // namespace mlir::rflow::analysis
