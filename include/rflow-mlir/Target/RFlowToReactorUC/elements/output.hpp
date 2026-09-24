//
// Created by tanneberger on 5/4/26.
//

#ifndef RFLOW_MLIR_OUTPUT_HPP
#define RFLOW_MLIR_OUTPUT_HPP

#include "../element_interface.hpp"
#include "../util/c_conversion.hpp"
#include "rflow-analysis/elements/output.hpp"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Target/RFlowToReactorUC/rflow_context.hpp"

#include <memory>

class CodeGenReactor;
class CodeGenOutput : public CodeGenElementInterface {
private:
  mlir::rflow::ReactorOp::PortInfo port_;
  std::shared_ptr<RFlowContext> rflow_context_;
  std::string reactor_name_;
  std::string output_name_;
  std::size_t sources_size_;
  std::string data_type_;
  std::size_t port_width_;
  friend class CodeGenReactor;

public:
  CodeGenOutput(mlir::rflow::ReactorOp::PortInfo port, mlir::rflow::ReactorOp parent_reactor,
                const std::shared_ptr<RFlowContext>& rflow_context)
      : port_(port)
      , rflow_context_(rflow_context) {
    reactor_name_ = parent_reactor.getName().str();
    output_name_ = port.name.str();
    sources_size_ = mlir::rflow::analysis::countOutputSources(port.arg, parent_reactor);
    auto outputTy = mlir::cast<mlir::rflow::OutputType>(port.type);
    data_type_ = to_c_type(outputTy.getElementType());
    if (auto inp = dyn_cast<mlir::rflow::OutputType>(port.type))
      port_width_ = inp.getWidth().value_or(1);
  };

  auto generate_struct(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_constructor(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_instantiation(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_initialization(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
};

#endif // RFLOW_MLIR_OUTPUT_HPP
