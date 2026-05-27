//
// Created by tanneberger on 5/4/26.
//

#ifndef RFLOW_MLIR_REACTOR_HPP
#define RFLOW_MLIR_REACTOR_HPP

#include "../element_interface.hpp"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"

class CodeGenReactor : public CodeGenElementInterface  {
private:
    mlir::rflow::ReactorOp reactor_op_;

    std::string reactor_name_;

    std::vector<mlir::rflow::InputOp> inputs_;
    std::vector<mlir::rflow::OutputOp> outputs_;
    std::vector<mlir::rflow::ActionOp> actions_;
    std::vector<mlir::rflow::TimerOp> timers_;
    std::vector<mlir::rflow::StateOp> states_;
    std::vector<mlir::rflow::ReactionOp> reactions_;
    std::vector<mlir::rflow::StartupOp> startups_;

public:
    CodeGenReactor(mlir::rflow::ReactorOp reactor_op) : reactor_op_(reactor_op) {
        reactor_name_ = reactor_op_.getName();
        this->analyze();
    };

    auto analyze() -> code_gen_status;
    auto generate_struct(llvm::raw_ostream& stream) -> code_gen_status final;
    auto generate_constructor(llvm::raw_ostream& stream) -> code_gen_status final;
    auto generate_instantiation(llvm::raw_ostream& stream) -> code_gen_status final;
    auto generate_initialization(llvm::raw_ostream& stream) -> code_gen_status final;
    auto generate_constructor_declaration(llvm::raw_ostream& stream) -> code_gen_status;

    auto generate_header_file(llvm::raw_ostream& stream) -> code_gen_status;
    auto generate_c_file(llvm::raw_ostream& stream) -> code_gen_status;
};


#endif // RFLOW_MLIR_REACTOR_HPP
