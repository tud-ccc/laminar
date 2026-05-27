
#include "rflow-mlir/Target/ReactorUC/elements/deployment.hpp"

#include "rflow-code-gen/elements/federate_instance.hpp"

#include <format>
#include <iostream>

auto CodeGenDeployment::generate() -> code_gen_status {
    std::string contents;
    llvm::raw_string_ostream stream(contents);

    for (auto op: deployment_op_->getOperands()) {
        op.print(stream);
    }

    for (auto attr : deployment_op_->getAttrs()) {
        stream << attr.getName().str() << ":" << attr.getValue() << "\n";
    }

    stream << deployment_op_->getAttr("sym_name") << "\n";

    stream << deployment_op_.getSymName();

    std::cout << contents << std::endl;

    return SUCCESS;
}

