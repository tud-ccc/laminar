//
// Created by tanneberger on 5/4/26.
//

#include "rflow-mlir/Target/ReactorUC/elements/action.hpp"

#include "rflow-code-gen/elements/federate_instance.hpp"

#include "llvm/Support/FormatVariadic.h"

#include <iostream>

auto CodeGenAction::get_max_pending_events() const -> std::size_t
{
    if (action_op_->hasAttr("max_pending_events")) {
        return action_op_
            ->getAttrOfType<mlir::IntegerAttr>("max_pending_events")
            .getInt();
    }
    return 10;
}
auto CodeGenAction::get_payload_type() const -> std::string
{
    if (action_op_->hasAttr("payload_type")) {
        return action_op_->getAttrOfType<mlir::StringAttr>("payload_type")
            .str();
    }
    return "int";
}

auto CodeGenAction::get_min_spacing() const -> CodeGenTimeValue
{
    if (action_op_->hasAttr("min_spacing")) {
        return {
            action_op_->getAttrOfType<mlir::rflow::TimeAttr>("min_spacing")};
    }
    return CodeGenTimeValue("MSEC", 0);
}

auto CodeGenAction::get_min_delay() const -> CodeGenTimeValue
{
    if (action_op_->hasAttr("min_delay"))
        return {action_op_->getAttrOfType<mlir::rflow::TimeAttr>("min_delay")};
    return CodeGenTimeValue("MSEC", 0);
}

auto CodeGenAction::generate_struct(llvm::raw_ostream &stream)
    -> code_gen_status
{
    stream << llvm::formatv(
        "LF_DEFINE_ACTION_STRUCT({0}, {1}, LOGICAL_ACTION, {2}, {3}, {4}, {5}, "
        "{6})\n",
        reactor_name_,
        action_name_,
        effect_size_,
        sources_size_,
        observers_size_,
        max_pending_events_,
        payload_type_);
    return SUCCESS;
}

auto CodeGenAction::generate_constructor(llvm::raw_ostream &stream)
    -> code_gen_status
{

    stream << llvm::formatv(
        "LF_DEFINE_ACTION_CTOR({0}, {1}, LOGICAL_ACTION, ACTION_POLICY_DEFER, "
        "{2}, {3}, {4}, {5}, {6})\n",
        reactor_name_,
        action_name_,
        effect_size_,
        sources_size_,
        observers_size_,
        max_pending_events_,
        payload_type_);
    return SUCCESS;
}

auto CodeGenAction::generate_instantiation(llvm::raw_ostream &stream)
    -> code_gen_status
{
    stream << llvm::formatv(
        "LF_ACTION_INSTANCE({0}, {1})\n",
        reactor_name_,
        action_name_);
    return SUCCESS;
}

auto CodeGenAction::generate_initialization(llvm::raw_ostream &stream)
    -> code_gen_status
{
    stream << llvm::formatv(
        "LF_INITIALIZE_ACTION({0}, {1}, {2}, {3})\n",
        reactor_name_,
        action_name_,
        min_spacing_.emit_code(),
        min_delay_.emit_code());
    return SUCCESS;
}
