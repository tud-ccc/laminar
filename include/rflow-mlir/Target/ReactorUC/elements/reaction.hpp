//
// Created by tanneberger on 5/4/26.
//

#ifndef RFLOW_MLIR_REACTION_HPP
#define RFLOW_MLIR_REACTION_HPP

#include "../element_interface.hpp"
#include "rflow-analysis/elements/reaction.hpp"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Target/ReactorUC/rflow_context.hpp"

#include <memory>

class CodeGenReaction : public CodeGenElementInterface {
  typedef enum { PORT = 0, ACTION = 1, TIMER = 2, STARTUP = 3 } ReactionInputType;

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

public:
  CodeGenReaction(mlir::rflow::ReactionOp reaction_op, const std::shared_ptr<RFlowContext>& rflow_context)
      : reaction_op_(reaction_op)
      , rflow_context_(rflow_context) {
    auto parent_reactor = reaction_op_.getParentOp<mlir::rflow::ReactorOp>();
    reactor_name_ = parent_reactor.getName().str();
    reaction_name_ = reaction_op_.getName().str();
    effect_size_ = mlir::rflow::analysis::countEffects(reaction_op_);

    auto sources = reaction_op_.getSources();
    auto effects = reaction_op_.getEffects();
    auto observer = reaction_op_.getObserves();

    for (auto source : sources) {
      source.dump();
    }

    // auto resolve_operand = [&](mlir::Value operand) -> ReactionInput {
    //   auto type = operand.getType();
    //   std::string name;
    //   ReactionInputType input_type = PORT;

    //  if (const auto block_arg = mlir::dyn_cast<mlir::BlockArgument>(operand)) {
    //    if (const std::size_t index = block_arg.getArgNumber(); index < number_of_inputs) {
    //      name = mlir::cast<mlir::StringAttr>(input_names[index]).getValue().str();
    //    } else if (const std::size_t output_index = index - number_of_inputs; output_index < number_of_outputs) {
    //      name = mlir::cast<mlir::StringAttr>(output_names[output_index]).getValue().str();
    //    } else {
    //      assert(false);
    //    }
    //  } else if (auto* definition_op = operand.getDefiningOp()) {
    //    if (mlir::isa<mlir::rflow::StartupOp>(definition_op)) {
    //      input_type = STARTUP;
    //      name = "startup";
    //    } else if (const auto sym_name = definition_op->getAttrOfType<mlir::StringAttr>("sym_name")) {
    //      name = sym_name.getValue().str();
    //    }
    //  }

    //  if (input_type == PORT) {
    //    if (mlir::isa<mlir::rflow::ActionType>(type))
    //      input_type = ACTION;
    //    else if (mlir::isa<mlir::rflow::TimerType>(type))
    //      input_type = TIMER;
    //  }

    //  return ReactionInput{input_type, name};
    //};

    // for (const auto operand : reaction_op_.getTriggers()) {
    //   triggers_.push_back(resolve_operand(operand));
    // }
    // for (const auto operand : reaction_op_.getObserves()) {
    //   observers_.push_back(resolve_operand(operand));
    // }
    // for (const auto operand : reaction_op_.getSources()) {
    //   sources_.push_back(resolve_operand(operand));
    // }
  };

  auto generate_struct(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_constructor(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_instantiation(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_initialization(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_dependencies(llvm::raw_ostream& stream) -> mlir::LogicalResult;
};

#endif // RFLOW_MLIR_REACTION_HPP
