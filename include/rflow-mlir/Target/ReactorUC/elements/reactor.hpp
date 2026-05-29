//
// Created by tanneberger on 5/4/26.
//

#ifndef RFLOW_MLIR_REACTOR_HPP
#define RFLOW_MLIR_REACTOR_HPP

#include "../element_interface.hpp"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Target/ReactorUC/rflow_context.hpp"

#include <filesystem>
#include <memory>

class CodeGenReactor : public CodeGenElementInterface {
private:
    mlir::rflow::ReactorOp reactor_op_;
    std::shared_ptr<RFlowContext> rflow_context_;
    std::filesystem::path base_path_;

    std::string reactor_name_;

    std::vector<mlir::rflow::InputOp> inputs_;
    std::vector<mlir::rflow::OutputOp> outputs_;
    std::vector<mlir::rflow::ActionOp> actions_;
    std::vector<mlir::rflow::TimerOp> timers_;
    std::vector<mlir::rflow::StateOp> states_;
    std::vector<mlir::rflow::ReactionOp> reactions_;
    std::vector<mlir::rflow::StartupOp> startups_;
    std::vector<mlir::rflow::InstanceOp> instances_;
    std::vector<mlir::rflow::ConnectOp> connect_ops_;

public:
    CodeGenReactor(
        mlir::rflow::ReactorOp reactor_op,
        const std::shared_ptr<RFlowContext> &rflow_context,
        const std::filesystem::path &base_path)
            : reactor_op_(reactor_op),
              rflow_context_(rflow_context),
              base_path_(base_path)
    {
        reactor_name_ = reactor_op_.getName();
        this->analyze();
        this->create_folder();
    };

    auto analyze() -> code_gen_status;
    auto create_folder() -> code_gen_status;

    auto generate_struct(llvm::raw_ostream &stream) -> code_gen_status final;
    auto generate_constructor(llvm::raw_ostream &stream)
        -> code_gen_status final;
    auto generate_instantiation(llvm::raw_ostream &stream)
        -> code_gen_status final;
    auto generate_initialization(llvm::raw_ostream &stream)
        -> code_gen_status final;
    auto generate_constructor_declaration(llvm::raw_ostream &stream)
        -> code_gen_status;

    auto generate_header_file() -> code_gen_status;
    auto generate_c_file() -> code_gen_status;
    auto generate_children() -> code_gen_status;
};

#endif // RFLOW_MLIR_REACTOR_HPP
