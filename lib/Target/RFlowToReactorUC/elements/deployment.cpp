
#include "rflow-mlir/Target/RFlowToReactorUC/elements/deployment.hpp"
#include "rflow-mlir/Target/RFlowToReactorUC/element_interface.hpp"
#include "rflow-mlir/Target/RFlowToReactorUC/elements/federate.hpp"

#include "llvm/Support/Debug.h"
#include "llvm/Support/raw_ostream.h"

#define DEBUG_TYPE "rflow-codegen"

auto CodeGenDeployment::generate() -> mlir::LogicalResult {
  std::string contents;
  llvm::raw_string_ostream stream(contents);
  auto base_path = base_path_;
  base_path.append(deployment_name_);

  for (auto instance_op : instance_ops_) {
    auto target_reference = instance_op.getReactorTypeAttr();
    mlir::SymbolTable symbolTable(rflow_context_->get_module_op());
    mlir::Operation* resolvedOp = symbolTable.lookup(target_reference.getValue());

    if (const auto reactor_op = llvm::dyn_cast_or_null<mlir::rflow::ReactorOp>(resolvedOp)) {
      auto federate_generator = CodeGenFederate(instance_op, reactor_op, rflow_context_, base_path);
      RETURN_IF_FAILED(federate_generator.generate());
    }
  }

  for (auto connect_op : connect_ops_) {
    stream << "found connect: " << connect_op.getSourcePort();
  }

  LLVM_DEBUG(llvm::dbgs() << contents << "\n");

  return mlir::success();
}
