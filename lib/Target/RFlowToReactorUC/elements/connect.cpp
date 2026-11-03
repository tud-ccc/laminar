//
// Created by tanneberger on 5/7/26.
//

#include "rflow-mlir/Target/RFlowToReactorUC/elements/connect.hpp"

#include "mlir/IR/SymbolTable.h"

#include "llvm/Support/Casting.h"
#include "llvm/Support/FormatVariadic.h"

#include <iostream>
#include <mlir/Support/LogicalResult.h>

auto CodeGenConnect::get_port_name(const std::string& source_instance, std::size_t index,
                                   bool is_output) -> std::string {

  auto parent_reactor = connect_op_->getParentOfType<mlir::rflow::ReactorOp>();
  std::string reactor_type;

  for (auto& op : parent_reactor.getOps()) {
    if (auto instance_op = llvm::dyn_cast<mlir::rflow::InstanceOp>(&op)) {
      if (mlir::dyn_cast<mlir::NameLoc>(instance_op.getLoc()).getName().str() != source_instance)
        continue;

      auto target_reference = instance_op.getReactorType();
      mlir::SymbolTable symbolTable(rflow_context_->get_module_op());
      mlir::Operation* resolvedOp = symbolTable.lookup(target_reference);

      if (auto reactorOp = llvm::dyn_cast_or_null<mlir::rflow::ReactorOp>(resolvedOp)) {
        if (is_output) {
          auto outputType = mlir::cast<mlir::rflow::OutputType>(reactorOp.getOutputTypes()[index]);
          port_width_ = outputType.getWidth().value_or(1);
          payload_type_ = to_c_type(outputType.getElementType());
          return llvm::dyn_cast<mlir::StringAttr>(reactorOp.getOutputNames()[index]).str();
        }
        return llvm::dyn_cast<mlir::StringAttr>(reactorOp.getInputNames()[index]).str();
      }

      llvm::report_fatal_error("Could not find Type");
    }
  }

  llvm::report_fatal_error("No instance or port with that name / index");
}
auto CodeGenConnect::generate_struct(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  if (is_delayed_) {
    stream << llvm::formatv("LF_DEFINE_DELAYED_CONNECTION_STRUCT(Reactor_{0}, conn_{1}_{2}_{3}, {4}, {5}, {6});\n",
                            reactor_name_, source_instance_name_, source_port_name_, unique_id, number_of_downstreams_,
                            payload_type_, buffer_size_);
    return mlir::success();
  }
  stream << llvm::formatv("LF_DEFINE_LOGICAL_CONNECTION_STRUCT(Reactor_{0},  conn_{1}_{2}_{3}, "
                          "{4});\n",
                          reactor_name_, source_instance_name_, source_port_name_, unique_id, number_of_downstreams_);
  return mlir::success();
}

auto CodeGenConnect::generate_constructor(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  if (is_delayed_) {
    stream << llvm::formatv("LF_DEFINE_DELAYED_CONNECTION_CTOR(Reactor_{0}, conn_{1}_{2}_{3}, {4}, {5}, {6});\n",
                            reactor_name_, source_instance_name_, source_port_name_, unique_id, number_of_downstreams_,
                            buffer_size_, is_physical_ ? "true" : "false");
    return mlir::success();
  }
  stream << llvm::formatv("LF_DEFINE_LOGICAL_CONNECTION_CTOR(Reactor_{0}, conn_{1}_{2}_{3}, "
                          "{4});\n",
                          reactor_name_, source_instance_name_, source_port_name_, unique_id, number_of_downstreams_);
  return mlir::success();
}

auto CodeGenConnect::generate_instantiation(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  if (is_delayed_) {
    stream << llvm::formatv("LF_DELAYED_CONNECTION_INSTANCE(Reactor_{0}, conn_{1}_{2}_{3}, {4}, {5});\n", reactor_name_,
                            source_instance_name_, source_port_name_, unique_id, source_bank_width, port_width_);
    return mlir::success();
  }
  stream << llvm::formatv("LF_LOGICAL_CONNECTION_INSTANCE(Reactor_{0}, conn_{1}_{2}_{3}, {4}, "
                          "{5});\n",
                          reactor_name_, source_instance_name_, source_port_name_, unique_id, source_bank_width,
                          port_width_);
  return mlir::success();
}

auto CodeGenConnect::generate_initialization(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  if (is_delayed_) {
    stream << llvm::formatv("LF_INITIALIZE_DELAYED_CONNECTION(Reactor_{0}, conn_{1}_{2}_{3}, {4}, {5}, {6});\n",
                            reactor_name_, source_instance_name_, source_port_name_, unique_id, delay_,
                            source_bank_width, port_width_);
    return mlir::success();
  }
  stream << llvm::formatv("LF_INITIALIZE_LOGICAL_CONNECTION(Reactor_{0}, conn_{1}_{2}_{3}, {4}, "
                          "{5});\n",
                          reactor_name_, source_instance_name_, source_port_name_, unique_id, source_bank_width,
                          port_width_);
  return mlir::success();
}

auto CodeGenConnect::generate_connect_channel(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  stream << llvm::formatv("    lf_connect((Connection *)&self->conn_{0}_{1}_{2}[{3}][{4}], (Port *) "
                          "&self->{0}[{3}].{1}[{4}],(Port *) &self->{5}[{6}].{7}[{8}]);\n",
                          source_instance_name_, source_port_name_, unique_id,
                          connect_op_.getSourceBankIndex().value_or(0), connect_op_.getSourcePortIndex().value_or(0),
                          dest_instance_name_, connect_op_.getDestBankIndex().value_or(0), dest_port_name_,
                          connect_op_.getDestPortIndex().value_or(0));

  return mlir::success();
}
