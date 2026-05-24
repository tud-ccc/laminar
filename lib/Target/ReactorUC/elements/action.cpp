//
// Created by tanneberger on 5/4/26.
//

#include "rflow-mlir/Target/ReactorUC/elements/action.hpp"

#include <format>


auto CodeGenAction::number_sources(llvm::raw_ostream& stream) -> std::size_t {
    for (auto op_operand: action_op_->getUsers()) {
        stream << op_operand-> << "\n";
    }

    return 0;
}
auto CodeGenAction::number_effects(llvm::raw_ostream& stream) -> std::size_t {
    for (auto& op_operand: action_op_->getUses()) {
        stream << op_operand.get() << "\n";
    }

    return 0;
}

auto CodeGenAction::generate_struct(llvm::raw_ostream& stream) -> code_gen_status {
    auto reactor_name = action_op_.getParentOp<mlir::rflow::ReactorOp>().getName().str();
    auto action_name = action_op_.getName().str();
    auto effect_size = number_effects(stream);
    auto sources_size = number_sources(stream);
    stream << std::format("LF_DEFINE_ACTION_STRUCT({}, {}, LOGICAL, {})\n", reactor_name, action_name, effect_size);
    return SUCCESS;
}

auto CodeGenAction::generate_constructor(llvm::raw_ostream& stream) -> code_gen_status {
    stream << "LF_TIMER_GENERATE_CTOR";
    return SUCCESS;
}

auto CodeGenAction::generate_instantiation(llvm::raw_ostream& stream) -> code_gen_status {
    stream << "LF_TIMER_INSTANTIATION";
    return SUCCESS;
}

auto CodeGenAction::generate_initialization(llvm::raw_ostream& stream) -> code_gen_status {
    stream << "LF_TIMER_INITIALIZATION";
    return SUCCESS;
}

