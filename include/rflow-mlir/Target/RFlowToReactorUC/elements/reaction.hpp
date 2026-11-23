//
// Created by tanneberger on 5/4/26.
//

#ifndef RFLOW_MLIR_REACTION_HPP
#define RFLOW_MLIR_REACTION_HPP

#include "../element_interface.hpp"
#include "rflow-analysis/elements/reaction.hpp"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Target/RFlowToReactorUC/rflow_context.hpp"
#include "mlir/IR/Value.h"
#include "llvm/Support/raw_ostream.h"
#include <string>

#include <memory>

class CodeGenReaction : public CodeGenElementInterface {
  typedef enum { PORT = 0, ACTION = 1, TIMER = 2, STARTUP = 3, SHUTDOWN = 4 } ReactionInputType;

  struct ReactionInput {
    ReactionInputType type;
    std::string name;
    std::size_t width = 1;
    bool multiport = false;
    // Set for a port of a child instance (`child.port`): the instance, its
    // reactor type and bank width. `name` is then the port name.
    std::string container{};
    std::string container_type{};
    std::size_t bank_width = 1;
  };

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

  ReactionInput makeReactionInput(llvm::StringRef name, mlir::Value value) {
    ReactionInput input;
    input.name = name.str();
    auto type = value.getType();
    if (auto get_port = mlir::rflow::analysis::getChildPort(value)) {
      auto instance = get_port.getInstance().getDefiningOp<mlir::rflow::InstanceOp>();
      auto [container, port] = name.split('.');
      input.container = container.str();
      if (auto name_loc = mlir::dyn_cast<mlir::NameLoc>(instance.getLoc()))
        input.container = name_loc.getName().str();
      input.container_type = instance.getReactorType().str();
      input.bank_width = instance.getWidth().value_or(1);
      input.name = get_port.getPortName().str();
    }

    if (llvm::isa<mlir::rflow::ActionType>(type)) {
      input.type = ACTION;
    } else if (llvm::isa<mlir::rflow::StartupType>(type)) {
      input.type = STARTUP;
    } else if (llvm::isa<mlir::rflow::ShutdownType>(type)) {
      input.type = SHUTDOWN;
    } else if (llvm::isa<mlir::rflow::TimerType>(type)) {
      input.type = TIMER;
    } else {
      input.type = PORT;
      if (auto port = mlir::dyn_cast<mlir::rflow::InputType>(type)) {
        input.width = port.getWidth().value_or(1);
        input.multiport = input.width > 1;
      } else if (auto port = mlir::dyn_cast<mlir::rflow::OutputType>(type)) {
        input.width = port.getWidth().value_or(1);
        input.multiport = input.width > 1;
      }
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
  /*
  static ReactionInput extractReactionInput(mlir::Value value) {
    ReactionInput input;

    if (auto* defOp = value.getDefiningOp()) {
      // Timer: carries a sym_name attribute for generated C names, but is not
      // an MLIR symbol.
      if (auto timerOp = llvm::dyn_cast<mlir::rflow::TimerOp>(defOp)) {
        input.type = TIMER;
        return input;
      }
      // Action: sym_name attribute holds the declared name
      if (auto actionOp = llvm::dyn_cast<mlir::rflow::ActionOp>(defOp)) {
        input.type = ACTION;
        return input;
      }
      // Startup / Shutdown: no field name required
      if (llvm::isa<mlir::rflow::StartupOp>(defOp)) {
        input.name = "";
        input.type = STARTUP;
        return input;
      }
      if (llvm::isa<mlir::rflow::ShutdownOp>(defOp)) {
        input.name = "";
        input.type = SHUTDOWN;
        return input;
      }
    } else if (auto blockArg = llvm::dyn_cast<mlir::BlockArgument>(value)) {
      // Block argument of ReactorOp: names are stored in input_names /
      // output_names array attributes, indexed by argument number.
      auto* parentOp = blockArg.getOwner()->getParentOp();
      if (auto reactorOp = llvm::dyn_cast<mlir::rflow::ReactorOp>(parentOp)) {
        unsigned argIdx = blockArg.getArgNumber();
        auto inputNames = reactorOp.getInputNames();
        if (argIdx < inputNames.size()) {
          input.name = mlir::cast<mlir::StringAttr>(inputNames[argIdx]).getValue().str();
        } else {
          unsigned outIdx = argIdx - static_cast<unsigned>(inputNames.size());
          auto outputNames = reactorOp.getOutputNames();
          if (outIdx < outputNames.size())
            input.name = mlir::cast<mlir::StringAttr>(outputNames[outIdx]).getValue().str();
        }
      }
      auto ty = value.getType();
      if (llvm::isa<mlir::rflow::ActionType>(ty)) {
        input.type = ACTION;
      } else if (llvm::isa<mlir::rflow::StartupType>(ty)) {
        input.type = STARTUP;
      } else if (llvm::isa<mlir::rflow::ShutdownType>(ty)) {
        input.type = SHUTDOWN;
      } else if (llvm::isa<mlir::rflow::TimerType>(ty)) {
        input.type = TIMER;
      } else {
        input.type = PORT;
      }
      return input;
    }

    input.name = "";
    input.type = PORT;
    return input;
  }
  */

public:
  CodeGenReaction(mlir::rflow::ReactionOp reaction_op, const std::shared_ptr<RFlowContext>& rflow_context)
      : reaction_op_(reaction_op)
      , rflow_context_(rflow_context) {
    auto parent_reactor = reaction_op_.getParentOp<mlir::rflow::ReactorOp>();
    reactor_name_ = parent_reactor.getSymName().str();
    reaction_name_ = reaction_op_.getSymName().value_or("").str();

    // auto functionType = mlir::cast<mlir::FunctionType>(reaction_op_.getFunctionType());
    // auto inputs = functionType.getInputs();
    // auto results = functionType.getResults();

    auto sources = getNameList(reaction_op_.getSources());
    auto sourcetypes = reaction_op_.getSourcetypes();
    for (auto [source, type] : llvm::zip(sources, sourcetypes)) {
      sources_.push_back(makeReactionInput(source, type));
    }

    auto effects = getNameList(reaction_op_.getEffects());
    auto effecttypes = reaction_op_.getEffecttypes();
    for (auto [effect, type] : llvm::zip(effects, effecttypes)) {
      effects_.push_back(makeReactionInput(effect, type));
    }

    auto observers = getNameList(reaction_op_.getObservers());
    auto observertypes = reaction_op_.getObservertypes();
    for (auto [observer, type] : llvm::zip(observers, observertypes)) {
      observers_.push_back(makeReactionInput(observer, type));
    }

    effect_size_ = 0;
    for (const auto& effect : effects_)
      effect_size_ += effect.width * effect.bank_width;
    priority_ = mlir::rflow::analysis::countPrecedingReactions(reaction_op_, parent_reactor);
  };

  auto generate_struct(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_constructor(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_instantiation(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_initialization(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_dependencies(llvm::raw_ostream& stream) -> mlir::LogicalResult override;

private:
  void generate_child_scopes(llvm::raw_ostream& stream);
  /// `self->name`, or `self->child[k].name` for every member k of a child.
  static std::vector<std::string> port_paths(const ReactionInput& input);
};

#endif // RFLOW_MLIR_REACTION_HPP
