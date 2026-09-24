//
// Created by tanneberger on 5/4/26.
//

#ifndef RFLOW_MLIR_REACTOR_HPP
#define RFLOW_MLIR_REACTOR_HPP

#include "../element_interface.hpp"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Target/RFlowToReactorUC/rflow_context.hpp"

#include "action.hpp"
#include "connect.hpp"
#include "input.hpp"
#include "instance.hpp"
#include "output.hpp"
#include "parameter.hpp"
#include "reaction.hpp"
#include "shutdown.hpp"
#include "startup.hpp"
#include "state.hpp"
#include "timer.hpp"

#include <filesystem>
#include <map>
#include <memory>
#include <vector>

class CodeGenReactor : public CodeGenElementInterface {
private:
  mlir::rflow::ReactorOp reactor_op_;
  mlir::rflow::InstanceOp instance_op_;
  std::shared_ptr<RFlowContext> rflow_context_;
  std::filesystem::path base_path_;

  std::string reactor_name_;

  mlir::StringAttr instance_name_;

  // Element generators — created once during analyze(), reused across all phases.
  std::vector<std::unique_ptr<CodeGenInstance>> instance_generators_;
  std::vector<std::unique_ptr<CodeGenStartup>> startup_generators_;
  std::vector<std::unique_ptr<CodeGenShutdown>> shutdown_generators_;
  std::vector<std::unique_ptr<CodeGenTimer>> timer_generators_;
  std::vector<std::unique_ptr<CodeGenAction>> action_generators_;
  std::vector<std::unique_ptr<CodeGenInput>> input_generators_;
  std::vector<std::unique_ptr<CodeGenOutput>> output_generators_;
  std::vector<std::unique_ptr<CodeGenReaction>> reaction_generators_;
  std::vector<std::unique_ptr<CodeGenState>> state_generators_;
  std::vector<std::unique_ptr<CodeGenParameter>> parameter_generators_;
  std::vector<std::unique_ptr<CodeGenConnect>> connect_generators_;

public:
  CodeGenReactor(mlir::rflow::ReactorOp reactor_op, mlir::rflow::InstanceOp instance_op,
                 const std::shared_ptr<RFlowContext>& rflow_context, const std::filesystem::path& base_path)
      : reactor_op_(reactor_op)
      , instance_op_(instance_op)
      , rflow_context_(rflow_context)
      , base_path_(base_path) {

    reactor_name_ = reactor_op_.getSymName();
    instance_name_ = mlir::dyn_cast<mlir::NameLoc>(instance_op_.getLoc()).getName();
    this->analyze();
  };

  auto analyze() -> mlir::LogicalResult;

  auto generate_struct(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_constructor(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_instantiation(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_initialization(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_constructor_declaration(llvm::raw_ostream& stream) -> mlir::LogicalResult;

  auto generate_constructor_signature(llvm::raw_ostream& stream) -> mlir::LogicalResult;
  auto generate_header_file() -> mlir::LogicalResult;
  auto generate_c_file() -> mlir::LogicalResult;
  auto generate_children() -> mlir::LogicalResult;
};

#endif // RFLOW_MLIR_REACTOR_HPP
