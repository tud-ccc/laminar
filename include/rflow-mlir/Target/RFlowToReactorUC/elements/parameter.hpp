//
// Created by tanneberger on 5/4/26.
//

#ifndef RFLOW_MLIR_PARAMETER_HPP
#define RFLOW_MLIR_PARAMETER_HPP

#include "../element_interface.hpp"
#include "rflow-mlir/Target/RFlowToReactorUC/rflow_context.hpp"
#include "rflow-mlir/Target/RFlowToReactorUC/util/c_conversion.hpp"

#include <memory>
#include <rflow-mlir/Dialect/RFlow/IR/RFlowOps.h>

class CodeGenParameter : public CodeGenElementInterface {
private:
  mlir::rflow::ParameterOp parameter_op_;
  std::shared_ptr<RFlowContext> rflow_context_;
  mlir::Attribute value_;

  std::string state_name_;
  std::string data_type_;
  std::string value_string_;

public:
  CodeGenParameter(mlir::rflow::ParameterOp parameter_op, const std::shared_ptr<RFlowContext>& rflow_context,
                   mlir::Attribute value)
      : parameter_op_(parameter_op)
      , rflow_context_(rflow_context)
      , value_(value) {

    state_name_ = mlir::dyn_cast<mlir::NameLoc>(parameter_op_.getLoc()).getName().str();

    mlir::failed(this->analyze());
  };
  CodeGenParameter(const std::shared_ptr<RFlowContext>& rflow_context, const std::string state_nm,
                   const std::string data_type, const std::string value_string)
      : rflow_context_(rflow_context)
      , state_name_(state_nm)
      , data_type_(data_type)
      , value_string_(value_string) {};

  auto analyze() -> mlir::LogicalResult;
  auto generate_struct(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_constructor(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_instantiation(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_initialization(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
};

#endif // RFLOW_MLIR_PARAMETER_HPP
