//
// Created by tanneberger on 5/4/26.
//

#ifndef RFLOW_MLIR_REACTION_HPP
#define RFLOW_MLIR_REACTION_HPP

#include "../element_interface.hpp"
#include "rflow-analysis/elements/reaction.hpp"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Target/ReactorUC/rflow_context.hpp"
#include "mlir/IR/Value.h"
#include "llvm/Support/raw_ostream.h"
#include <string>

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
  std::size_t priority_;

  std::vector<ReactionInput> sources_{};
  std::vector<ReactionInput> effects_{};
  std::vector<ReactionInput> observers_{};

  ReactionInput makeReactionInput(llvm::StringRef name, mlir::Type type) {
    ReactionInput input;
    input.name = name.str();

    if (llvm::isa<mlir::rflow::ActionType>(type)) {
      input.type = ACTION;
    } else if (llvm::isa<mlir::rflow::TriggerType>(type)) {
      input.type = STARTUP;
    } else if (llvm::isa<mlir::rflow::TimerType>(type)) {
      input.type = TIMER;
    } else {
      input.type = PORT;
    }
    return input;
  }

  static std::vector<std::string> getNameList(mlir::ArrayAttr names) {
    std::vector<std::string> result;
    result.reserve(names.size());
    for (auto attr : names)
      result.push_back(mlir::cast<mlir::StringAttr>(attr).getValue().str());
    return result;
  }

public:
  CodeGenReaction(mlir::rflow::ReactionOp reaction_op, const std::shared_ptr<RFlowContext>& rflow_context)
      : reaction_op_(reaction_op)
      , rflow_context_(rflow_context) {
    auto parent_reactor = reaction_op_.getParentOp<mlir::rflow::ReactorOp>();

    reactor_name_ = parent_reactor.getSymName().str();
    reaction_name_ = reaction_op_.getSymName().str();

    auto functionType = mlir::cast<mlir::FunctionType>(reaction_op_.getFunctionType());
    auto inputs = functionType.getInputs();
    auto results = functionType.getResults();

    auto triggers = getNameList(reaction_op_.getTriggers());
    for (auto [index, source] : llvm::enumerate(triggers)) {
      auto type = index < inputs.size() ? inputs[index] : mlir::Type();
      sources_.push_back(makeReactionInput(source, type));
    }

    auto effects = getNameList(reaction_op_.getSources());
    for (auto [index, effect] : llvm::enumerate(effects)) {
      auto type = index < results.size() ? results[index] : mlir::Type();
      effects_.push_back(makeReactionInput(effect, type));
    }

    auto observers = getNameList(reaction_op_.getObserves());
    for (auto [index, observer] : llvm::enumerate(observers)) {
      auto inputIndex = triggers.size() + index;
      auto type = inputIndex < inputs.size() ? inputs[inputIndex] : mlir::Type();
      observers_.push_back(makeReactionInput(observer, type));
    }

    effect_size_ = effects_.size();
    priority_ = mlir::rflow::analysis::countPrecedingReactions(reaction_op_, parent_reactor);
  };

  auto generate_struct(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_constructor(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_instantiation(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_initialization(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_dependencies(llvm::raw_ostream& stream) -> mlir::LogicalResult override;
};

#endif // RFLOW_MLIR_REACTION_HPP
