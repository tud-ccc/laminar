
#include "rflow-mlir/Target/ReactorUC/elements/deployment.hpp"

#include "rflow-analysis/elements/federate_instance.hpp"
#include "rflow-mlir/Target/ReactorUC/elements/federate.hpp"
#include "rflow-mlir/Target/ReactorUC/elements/reactor.hpp"

#include <iostream>

auto CodeGenDeployment::generate() -> code_gen_status
{
    std::string contents;
    llvm::raw_string_ostream stream(contents);

    deployment_name_ =
        deployment_op_->getAttrOfType<mlir::StringAttr>("sym_name").str();

    for (auto &region : deployment_op_->getRegions()) {
        for (auto &block : region.getBlocks()) {
            for (auto &op : block.getOperations()) {
                if (auto instance_op =
                        llvm::dyn_cast<mlir::rflow::InstanceOp>(&op)) {
                    auto target_reference = instance_op.getReactorTypeAttr();
                    mlir::SymbolTable symbolTable(
                        rflow_context_->get_module_op());
                    mlir::Operation* resolvedOp =
                        symbolTable.lookup(target_reference.getValue());

                    if (auto reactor_op =
                            llvm::dyn_cast_or_null<mlir::rflow::ReactorOp>(
                                resolvedOp)) {
                        auto federate_generator = CodeGenFederate(
                            reactor_op,
                            rflow_context_,
                            base_path_);
                        federate_generator.generate();

                    } else {
                    }
                }
                if (auto connectOp =
                        llvm::dyn_cast<mlir::rflow::ConnectOp>(&op)) {
                    stream << "found connect: " << connectOp.getSourcePort();
                }
            }
        }
    }

    std::cout << contents << std::endl;

    return SUCCESS;
}
