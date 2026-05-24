//
// Created by tanneberger on 5/7/26.
//

#ifndef RFLOW_MLIR_FEDERATE_INSTANCE_HPP
#define RFLOW_MLIR_FEDERATE_INSTANCE_HPP

#include "../element_interface.hpp"
#include <string>

/// Code generator for a child reactor instance within a federate
class CodeGenFederateInstance : public CodeGenElementInterface {
public:
    CodeGenFederateInstance(
        const std::string& parent_name,
        const std::string& reactor_type,
        const std::string& instance_name,
        int bank_width = 1
    );

    auto generate_struct(llvm::raw_ostream& stream) -> code_gen_status final;
    auto generate_constructor(llvm::raw_ostream& stream) -> code_gen_status final;
    auto generate_instantiation(llvm::raw_ostream& stream) -> code_gen_status final;
    auto generate_initialization(llvm::raw_ostream& stream) -> code_gen_status final;

private:
    std::string parent_name_;
    std::string reactor_type_;
    std::string instance_name_;
    int bank_width_;
};

#endif // RFLOW_MLIR_FEDERATE_INSTANCE_HPP
