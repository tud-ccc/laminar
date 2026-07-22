//
// Created by tanneberger on 7/22/26.
//

#include "rflow-mlir/Dialect/RFlow/Transforms/RflowToQSRIR/hyperperiod.hpp"

void HyperperiodExplorer::analyze_federate(mlir::rflow::InstanceOp instance, mlir::rflow::ReactorOp reactor_op) {

}

void HyperperiodExplorer::find_hyperperiod() {
  module_->walk([&](mlir::rflow::DeploymentOp deployment_op) {
    for (auto& region : deployment_op->getRegions()) {
      for (auto& block : region.getBlocks()) {
        for (auto& op : block.getOperations()) {
          if (auto instance_op = llvm::dyn_cast<mlir::rflow::InstanceOp>(&op)) {
            auto target_reference = instance_op.getReactorTypeAttr();
            mlir::SymbolTable symbolTable(module_);
            mlir::Operation* resolvedOp = symbolTable.lookup(target_reference.getValue());

            if (const auto reactor_op = llvm::dyn_cast_or_null<mlir::rflow::ReactorOp>(resolvedOp)) {
              analyze_federate(instance_op, reactor_op);
            }
          }
          if (auto connectOp = llvm::dyn_cast<mlir::rflow::ConnectOp>(&op)) {
          }
        }
      }
    }
  });
}
