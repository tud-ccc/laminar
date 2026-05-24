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
public:
    CodeGenReactor(mlir::rflow::ReactorOp reactor_op) : reactor_op_(reactor_op) {
        reactor_name_ = reactor_op_.getName();
    };

    auto generate_struct(llvm::raw_ostream& stream) -> code_gen_status final;
    auto generate_constructor(llvm::raw_ostream& stream) -> code_gen_status final;
    auto generate_instantiation(llvm::raw_ostream& stream) -> code_gen_status final;
    auto generate_initialization(llvm::raw_ostream& stream) -> code_gen_status final;
};


#endif // RFLOW_MLIR_REACTOR_HPP
