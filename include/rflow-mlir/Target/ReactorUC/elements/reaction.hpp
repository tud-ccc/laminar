//
// Created by tanneberger on 5/4/26.
//

#ifndef RFLOW_MLIR_REACTION_HPP
#define RFLOW_MLIR_REACTION_HPP

#include "../element_interface.hpp"
#include "rflow-analysis/elements/federate_instance.hpp"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Target/ReactorUC/rflow_context.hpp"

#include <iostream>
#include <memory>

class CodeGenReaction : public CodeGenElementInterface {
    typedef enum {
        PORT = 0,
        ACTION = 1,
        TIMER = 2,
        STARTUP = 3
    } ReactionInputType;

    typedef struct {
        ReactionInputType type;
        std::string name;
    } ReactionInput;

private:
    mlir::rflow::ReactionOp reaction_op_;
    std::shared_ptr<RFlowContext> rflow_context_;
    std::string reactor_name_;
    std::string reaction_name_;
    std::size_t effect_size_;

    std::vector<ReactionInput> triggers_{};
    std::vector<ReactionInput> sources_{};
    std::vector<ReactionInput> observers_{};

    auto convert_to_c(
        mlir::Region &region,
        mlir::MLIRContext* ctx,
        llvm::raw_ostream &stream) -> code_gen_status;

public:
    CodeGenReaction(
        mlir::rflow::ReactionOp reaction_op,
        const std::shared_ptr<RFlowContext> &rflow_context)
            : reaction_op_(reaction_op),
              rflow_context_(rflow_context)
    {
        auto parent_reactor =
            reaction_op_.getParentOp<mlir::rflow::ReactorOp>();
        reactor_name_ = parent_reactor.getName().str();
        reaction_name_ = reaction_op_.getName().str();
        effect_size_ = mlir::rflow::analysis::countEffects(reaction_op_);

        for (auto operand : reaction_op_.getOperands()) {
            auto type = operand.getType();
            std::string name;

            // Get the name: either from block argument names or from defining
            // op's sym_name
            if (auto blockArg = mlir::dyn_cast<mlir::BlockArgument>(operand)) {
                // Block arguments are ports - look up name in reactor's arrays
                unsigned idx = blockArg.getArgNumber();
                auto names = parent_reactor.getInputNames();
                if (idx < names.size()) {
                    name = mlir::cast<mlir::StringAttr>(names[idx])
                               .getValue()
                               .str();
                }
            } else if (auto* defOp = operand.getDefiningOp()) {
                // Try to get sym_name attribute (works for StateOp, ActionOp,
                // ParameterOp)
                if (auto symName =
                        defOp->getAttrOfType<mlir::StringAttr>("sym_name")) {
                    name = symName.getValue().str();
                }
            }

            // Determine input type from the MLIR type
            ReactionInputType input_type = PORT;
            if (mlir::isa<mlir::rflow::ActionType>(type)) {
                input_type = ACTION;
            } else if (mlir::isa<
                           mlir::rflow::TimerType,
                           mlir::rflow::TriggerType>(type)) {
                input_type = TIMER;
            }

            triggers_.push_back(ReactionInput{input_type, name});
        }
    };

    auto generate_struct(llvm::raw_ostream &stream) -> code_gen_status final;
    auto generate_constructor(llvm::raw_ostream &stream)
        -> code_gen_status final;
    auto generate_instantiation(llvm::raw_ostream &stream)
        -> code_gen_status final;
    auto generate_initialization(llvm::raw_ostream &stream)
        -> code_gen_status final;
    auto generate_dependencies(llvm::raw_ostream &stream) -> code_gen_status;
};

#endif // RFLOW_MLIR_REACTION_HPP
