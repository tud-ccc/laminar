//
// Created by tanneberger on 5/7/26.
//

#ifndef RFLOW_MLIR_CONNECT_HPP
#define RFLOW_MLIR_CONNECT_HPP

#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Target/RFlowToReactorUC/element_interface.hpp"
#include "rflow-mlir/Target/RFlowToReactorUC/rflow_context.hpp"
#include "rflow-mlir/Target/RFlowToReactorUC/util/c_conversion.hpp"
#include "rflow-analysis/elements/connect.hpp"

#include <memory>
#include <mlir/IR/Location.h>
#include <string>

class CodeGenReactor;
/// Code generator for connections
class CodeGenConnect : public CodeGenElementInterface {
  mlir::rflow::ConnectOp connect_op_;
  std::shared_ptr<RFlowContext> rflow_context_;

  std::string reactor_name_;
  std::string source_instance_name_;
  std::string source_port_name_;
  std::string dest_instance_name_;
  std::string dest_port_name_;
  std::size_t number_of_downstreams_;
  std::size_t port_width_;
  std::size_t source_bank_width;
  std::string payload_type_;
  int64_t delay_;
  std::size_t buffer_size_;
  bool is_delayed_;
  bool is_physical_;
  int unique_id;
  friend class CodeGenReactor;

public:
  CodeGenConnect(mlir::rflow::ConnectOp connect_op, const std::shared_ptr<RFlowContext>& rflow_context)
      : connect_op_(connect_op)
      , rflow_context_(rflow_context) {
    if (mlir::rflow::ReactorOp parent_reactor = connect_op_->getParentOfType<mlir::rflow::ReactorOp>())
      reactor_name_ = parent_reactor.getSymName();
    unique_id = connect_op_.getUniqueId().value_or(0);
    is_delayed_ = connect_op_.getAfter().has_value();
    delay_ = connect_op_.getAfter().value_or(0);
    buffer_size_ = connect_op_.getBuffer().value_or(1);
    is_physical_ = connect_op_.getIsPhysicalPort();
    if (auto connect_src_instance = dyn_cast<mlir::rflow::InstanceOp>(connect_op_.getSource().getDefiningOp())) {
      if (auto name_loc = mlir::dyn_cast<mlir::NameLoc>(connect_src_instance->getLoc()))
        source_instance_name_ = name_loc.getName().str(); // "@ping"
      source_bank_width = connect_src_instance.getWidth().value_or(1);
    }
    if (auto connect_dest_instance = dyn_cast<mlir::rflow::InstanceOp>(connect_op_.getDest().getDefiningOp())) {
      if (auto name_loc = mlir::dyn_cast<mlir::NameLoc>(connect_dest_instance->getLoc()))
        dest_instance_name_ = name_loc.getName().str(); // "@ping"
    }
    uint64_t sourcePortIndex = connect_op_.getSourcePort(); // 0
    uint64_t destPortIndex = connect_op_.getDestPort();     // 0

    std::string destInst = {};
    if (auto connect_dest_op = connect_op_.getDest().getDefiningOp())
      if (auto name_loc = mlir::dyn_cast<mlir::NameLoc>(connect_dest_op->getLoc()))
        destInst = name_loc.getName().str(); // "@ping"
    // TODO: uint64_t destPort = connect_op_.getDestPort();              // 0

    if (auto parent_reactor = connect_op_->getParentOfType<mlir::rflow::ReactorOp>())
      number_of_downstreams_ = mlir::rflow::analysis::countInstanceOutputConnections(
          source_instance_name_, sourcePortIndex, parent_reactor.getBody().front());

    port_width_ = 1;

    source_port_name_ = get_port_name(source_instance_name_, sourcePortIndex, true);
    dest_port_name_ = get_port_name(dest_instance_name_, destPortIndex, false);
  };

  auto get_port_name(const std::string& source_instance, std::size_t port_index, bool is_output) -> std::string;

  auto generate_struct(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_constructor(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_instantiation(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_initialization(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_connect_channel(llvm::raw_ostream& stream) -> mlir::LogicalResult;
};

#endif // RFLOW_MLIR_CONNECT_HPP
