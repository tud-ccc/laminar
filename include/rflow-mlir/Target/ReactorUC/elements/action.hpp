//
// Created by tanneberger on 5/4/26.
//

#ifndef RFLOW_MLIR_ACTION_HPP
#define RFLOW_MLIR_ACTION_HPP

#include "../element_interface.hpp"
#include "../util/time.hpp"
#include "action.hpp"
#include "rflow-code-gen/elements/federate_instance.hpp"
#include "rflow-mlir/Target/ReactorUC/rflow_context.hpp"

#include <memory>
#include <rflow-mlir/Dialect/RFlow/IR/RFlowOps.h>

class CodeGenAction : public CodeGenElementInterface {
private:
    mlir::rflow::ActionOp action_op_;
    std::shared_ptr<RFlowContext> rflow_context_;
    std::string reactor_name_;
    std::string action_name_;
    std::size_t effect_size_;
    std::size_t sources_size_;
    std::size_t observers_size_;
    std::size_t max_pending_events_;
    std::string payload_type_;
    CodeGenTimeValue min_spacing_;
    CodeGenTimeValue min_delay_;

    auto get_max_pending_events() const -> std::size_t;
    auto get_payload_type() const -> std::string;
    auto get_min_spacing() const -> CodeGenTimeValue;
    auto get_min_delay() const -> CodeGenTimeValue;

public:
    CodeGenAction(
        mlir::rflow::ActionOp action_op,
        const std::shared_ptr<RFlowContext> &rflow_context)
            : action_op_(action_op),
              rflow_context_(rflow_context),
              min_spacing_(get_min_spacing()),
              min_delay_(get_min_delay())
    {
        auto parent_reactor = action_op_.getParentOp<mlir::rflow::ReactorOp>();
        reactor_name_ = parent_reactor.getName().str();
        action_name_ = action_op_.getName().str();
        effect_size_ = mlir::rflow::analysis::countActionEffects(
            action_op_.getResult(),
            parent_reactor);
        sources_size_ = mlir::rflow::analysis::countActionSources(
            action_op_.getResult(),
            parent_reactor);
        observers_size_ = mlir::rflow::analysis::countActionObservers(
            action_op_.getResult(),
            parent_reactor);
        max_pending_events_ = get_max_pending_events();
        payload_type_ = get_payload_type();
    };

    auto generate_struct(llvm::raw_ostream &stream) -> code_gen_status final;
    auto generate_constructor(llvm::raw_ostream &stream)
        -> code_gen_status final;
    auto generate_instantiation(llvm::raw_ostream &stream)
        -> code_gen_status final;
    auto generate_initialization(llvm::raw_ostream &stream)
        -> code_gen_status final;
};

#endif // RFLOW_MLIR_ACTION_HPP
