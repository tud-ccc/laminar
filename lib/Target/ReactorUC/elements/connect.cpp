//
// Created by tanneberger on 5/7/26.
//

#include "rflow-mlir/Target/ReactorUC/elements/connect.hpp"

#include "mlir/IR/SymbolTable.h"

#include "llvm/Support/Casting.h"

#include <format>
#include <iostream>

auto CodeGenConnect::get_port_name(
    const std::string &source_instance,
    std::size_t index,
    bool is_output) -> std::string
{

    auto parent_reactor =
        connect_op_->getParentOfType<mlir::rflow::ReactorOp>();
    std::string reactor_type;

    for (auto &op : parent_reactor.getOps()) {
        if (auto instance_op = llvm::dyn_cast<mlir::rflow::InstanceOp>(&op)) {
            if (instance_op.getSymName() != source_instance) {
                continue;
            }

            auto target_reference = instance_op.getReactorTypeAttr();
            mlir::SymbolTable symbolTable(module_op_);
            mlir::Operation* resolvedOp =
                symbolTable.lookup(target_reference.getValue());

            if (auto reactorOp = llvm::dyn_cast_or_null<mlir::rflow::ReactorOp>(
                    resolvedOp)) {
                if (is_output) {
                    return llvm::dyn_cast<mlir::StringAttr>(
                               reactorOp.getInputNames()[index])
                        .str();
                } else {
                    return llvm::dyn_cast<mlir::StringAttr>(
                               reactorOp.getOutputNames()[index])
                        .str();
                }
            }

            llvm::report_fatal_error("Could not find Type");
        }
    }

    llvm::report_fatal_error("No instance or port with that name / index");
}
auto CodeGenConnect::generate_struct(llvm::raw_ostream &stream)
    -> code_gen_status
{
    stream << std::format(
        "LF_DEFINE_LOGICAL_CONNECTION_STRUCT(Reactor_{},  conn_{}_{}_{}, "
        "{});\n",
        reactor_name_,
        source_instance_name_,
        source_port_name_,
        0,
        number_of_downstreams_);
    return SUCCESS;
}

auto CodeGenConnect::generate_constructor(llvm::raw_ostream &stream)
    -> code_gen_status
{
    stream << std::format(
        "LF_DEFINE_LOGICAL_CONNECTION_CTOR(Reactor_{}, conn_{}_{}_{}, {});\n",
        reactor_name_,
        source_instance_name_,
        source_port_name_,
        0,
        number_of_downstreams_);
    return SUCCESS;
}

auto CodeGenConnect::generate_instantiation(llvm::raw_ostream &stream)
    -> code_gen_status
{
    stream << std::format(
        "LF_LOGICAL_CONNECTION_INSTANCE(Reactor_{}, conn_{}_{}_{}, 1, 1);\n",
        reactor_name_,
        source_instance_name_,
        source_port_name_,
        0,
        number_of_downstreams_,
        port_width_);
    return SUCCESS;
}

auto CodeGenConnect::generate_initialization(llvm::raw_ostream &stream)
    -> code_gen_status
{
    stream << std::format(
        "LF_INITIALIZE_LOGICAL_CONNECTION(Reactor_{}, conn_{}_{}_{}, 1, 1);\n",
        reactor_name_,
        source_instance_name_,
        source_port_name_,
        0,
        number_of_downstreams_,
        port_width_);

    return SUCCESS;
}