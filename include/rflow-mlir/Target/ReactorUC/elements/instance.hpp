//
// Created by tanneberger on 5/7/26.
//

#ifndef RFLOW_MLIR_INSTANCE_HPP
#define RFLOW_MLIR_INSTANCE_HPP

#include "../element_interface.hpp"
#include "rflow-code-gen/elements/federate_instance.hpp"

#include <string>

class CodeGenInstance : public CodeGenElementInterface {
    mlir::rflow::InstanceOp instance_op_;
    mlir::ModuleOp module_op_;

    std::string instance_name_;
    std::string reactor_type_;
    std::size_t bank_width_ = 0;

public:
    CodeGenInstance(
        mlir::rflow::InstanceOp instance_op,
        mlir::ModuleOp module_op)
            : instance_op_(instance_op),
              module_op_(module_op)
    {
        instance_name_ = instance_op_.getSymName();
        reactor_type_ = instance_op_.getReactorType();
        bank_width_ = 1;
    };

    auto generate_struct(llvm::raw_ostream &stream) -> code_gen_status final;
    auto generate_constructor(llvm::raw_ostream &stream)
        -> code_gen_status final;
    auto generate_instantiation(llvm::raw_ostream &stream)
        -> code_gen_status final;
    auto generate_initialization(llvm::raw_ostream &stream)
        -> code_gen_status final;
};

#endif // RFLOW_MLIR_INSTANCE_HPP
