#ifndef RFLOW_MLIR_ELEMENT_INTERFACE_HPP
#define RFLOW_MLIR_ELEMENT_INTERFACE_HPP

#include "rflow-mlir/Dialect/RFlow/IR/RFlowTypes.h"

enum code_gen_status { FAILED = 1, SUCCESS = 2 };

class CodeGenElementInterface {
public:
    virtual ~CodeGenElementInterface() = default;
    virtual auto generate_struct(llvm::raw_ostream &stream)
        -> code_gen_status = 0;
    virtual auto generate_constructor(llvm::raw_ostream &stream)
        -> code_gen_status = 0;
    virtual auto generate_instantiation(llvm::raw_ostream &stream)
        -> code_gen_status = 0;
    virtual auto generate_initialization(llvm::raw_ostream &stream)
        -> code_gen_status = 0;
};

#endif // RFLOW_MLIR_ELEMENT_INTERFACE_HPP
