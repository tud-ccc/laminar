//
// Created by tanneberger on 5/4/26.
//

#include "rflow-mlir/Target/RFlowToReactorUC/elements/action.hpp"
#include "rflow-mlir/Target/RFlowToReactorUC/util/c_conversion.hpp"

#include "llvm/Support/FormatVariadic.h"

auto CodeGenAction::get_max_pending_events() const -> std::size_t {
  if (action_op_->hasAttr("max_pending_events")) {
    return action_op_->getAttrOfType<mlir::IntegerAttr>("max_pending_events").getInt();
  }
  return 1; // TODO: Previous value was set to 10
}
auto CodeGenAction::get_payload_type() const -> std::string {
  if (auto payloadType = action_op_->getAttrOfType<mlir::TypeAttr>("payload_type"))
    return to_c_type(payloadType.getValue());
  return "void";
}

auto CodeGenAction::get_min_spacing() const -> CodeGenTimeValue {
  if (action_op_->hasAttr("min_spacing")) {
    return CodeGenTimeValue(action_op_->getAttrOfType<mlir::IntegerAttr>("min_spacing").getInt());
  }
  return CodeGenTimeValue(0);
}

auto CodeGenAction::get_min_delay() const -> CodeGenTimeValue {
  if (action_op_->hasAttr("min_delay"))
    return CodeGenTimeValue(action_op_->getAttrOfType<mlir::IntegerAttr>("min_delay").getInt());
  return CodeGenTimeValue(0);
}

auto CodeGenAction::generate_struct(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  if (payload_type_ == "void")
    stream << llvm::formatv("LF_DEFINE_ACTION_STRUCT_VOID(Reactor_{0}, {1}, LogicalAction, {2}, {3}, {4}, {5} );\n",
                            reactor_name_, action_name_, effect_size_, sources_size_, observers_size_,
                            max_pending_events_);
  else
    stream << llvm::formatv("LF_DEFINE_ACTION_STRUCT(Reactor_{0}, {1}, LogicalAction, {2}, {3}, {4}, {5}, "
                            "{6});\n",
                            reactor_name_, action_name_, effect_size_, sources_size_, observers_size_,
                            max_pending_events_, payload_type_);
  return mlir::success();
}

auto CodeGenAction::generate_constructor(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  if (payload_type_ == "void")
    stream << llvm::formatv("LF_DEFINE_ACTION_CTOR_VOID(Reactor_{0}, {1}, LogicalAction, "
                            "{2}, {3}, {4}, {5});\n",
                            reactor_name_, action_name_, effect_size_, sources_size_, observers_size_,
                            max_pending_events_);
  else
    stream << llvm::formatv("LF_DEFINE_ACTION_CTOR(Reactor_{0}, {1}, LogicalAction, "
                            "{2}, {3}, {4}, {5}, {6});\n",
                            reactor_name_, action_name_, effect_size_, sources_size_, observers_size_,
                            max_pending_events_, payload_type_);
  return mlir::success();
}

auto CodeGenAction::generate_instantiation(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  stream << llvm::formatv("LF_ACTION_INSTANCE(Reactor_{0}, {1});\n", reactor_name_, action_name_);
  return mlir::success();
}

auto CodeGenAction::generate_initialization(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  stream << llvm::formatv("LF_INITIALIZE_ACTION(Reactor_{0}, {1}, {2}, {3});\n", reactor_name_, action_name_,
                          min_delay_.emit_code(), min_spacing_.emit_code());
  return mlir::success();
}
