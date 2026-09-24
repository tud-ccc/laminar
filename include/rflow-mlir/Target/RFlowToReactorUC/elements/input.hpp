//
// Created by tanneberger on 5/4/26.
//

#ifndef RFLOW_MLIR_INPUT_HPP
#define RFLOW_MLIR_INPUT_HPP

#include "rflow-mlir/Target/RFlowToReactorUC/element_interface.hpp"
#include "rflow-mlir/Target/RFlowToReactorUC/util/c_conversion.hpp"
#include "rflow-mlir/Target/RFlowToReactorUC/rflow_context.hpp"
#include "rflow-analysis/elements/input.hpp"

#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"

#include <iostream>
#include <memory>

class CodeGenReactor;
class CodeGenInput : public CodeGenElementInterface {
private:
  mlir::rflow::ReactorOp::PortInfo port_;
  std::shared_ptr<RFlowContext> rflow_context_;
  std::string reactor_name_;
  std::string input_name_;
  std::size_t effect_size_;
  std::size_t observers_size_;
  std::string data_type_;
  std::size_t num_conns_out_;
  std::size_t port_width_;
  friend class CodeGenReactor;

public:
  CodeGenInput(mlir::rflow::ReactorOp::PortInfo port, mlir::rflow::ReactorOp parent_reactor,
               const std::shared_ptr<RFlowContext>& rflow_context)
      : port_(port)
      , rflow_context_(rflow_context) {
    reactor_name_ = parent_reactor.getName().str();
    input_name_ = port.name.str();
    effect_size_ = mlir::rflow::analysis::countInputSources(port.arg, parent_reactor);
    observers_size_ = mlir::rflow::analysis::countInputObservers(port.arg, parent_reactor);
    auto inputTy = mlir::cast<mlir::rflow::InputType>(port.type);
    data_type_ = to_c_type(inputTy.getElementType());
    num_conns_out_ = mlir::rflow::analysis::countInputConnectionsOut(port.arg, parent_reactor);
    if (auto inp = dyn_cast<mlir::rflow::InputType>(port.type))
      port_width_ = inp.getWidth().value_or(1);
    else
      port_width_ = 1;
  };
  auto generate_struct(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_constructor(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_instantiation(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_initialization(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
};

#endif // RFLOW_MLIR_INPUT_HPP
