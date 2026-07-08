//
// Created by tanneberger on 5/7/26.
//

#ifndef RFLOW_MLIR_CONNECT_HPP
#define RFLOW_MLIR_CONNECT_HPP

#include "rflow-mlir/Target/ReactorUC/element_interface.hpp"
#include "rflow-mlir/Target/ReactorUC/rflow_context.hpp"
#include "rflow-analysis/elements/connect.hpp"

#include <memory>
#include <string>

/// Code generator for connections
class CodeGenConnect : public CodeGenElementInterface {
  mlir::rflow::ConnectOp connect_op_;
  std::shared_ptr<RFlowContext> rflow_context_;

  std::string reactor_name_;
  std::string source_instance_name_;
  std::string source_port_name_;
  std::size_t number_of_downstreams_;
  std::size_t port_width_;

public:
  CodeGenConnect(mlir::rflow::ConnectOp connect_op, const std::shared_ptr<RFlowContext>& rflow_context)
      : connect_op_(connect_op)
      , rflow_context_(rflow_context) {
    auto parent_reactor = connect_op_->getParentOfType<mlir::rflow::ReactorOp>();
    reactor_name_ = mlir::dyn_cast<mlir::NameLoc>(parent_reactor.getLoc()).getName().str();
    source_instance_name_ = connect_op_.getSourceInstance().str(); // "@ping"
    uint64_t sourcePortIndex = connect_op_.getSourcePort();        // 0

    std::string destInst = connect_op_.getDestInstance().str(); // "@pong"
    // TODO: uint64_t destPort = connect_op_.getDestPort();              // 0

    number_of_downstreams_ = mlir::rflow::analysis::countInstanceOutputConnections(
        source_instance_name_, sourcePortIndex, parent_reactor.getBody().front());
    port_width_ = 1;

    source_port_name_ = get_port_name(source_instance_name_, sourcePortIndex, false);
  };

  auto get_port_name(const std::string& source_instance, std::size_t port_index, bool is_output) -> std::string;

  auto generate_struct(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_constructor(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_instantiation(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
  auto generate_initialization(llvm::raw_ostream& stream) -> mlir::LogicalResult final;
};

#endif // RFLOW_MLIR_CONNECT_HPP
