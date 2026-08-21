#include "mlir/Dialect/Func/IR/FuncOps.h"
#include "mlir/Dialect/LLVMIR/LLVMDialect.h"
#include "mlir/IR/BuiltinOps.h"
#include "mlir/Pass/Pass.h"
#include "rflow-mlir/Dialect/QSRIR/IR/QSRIROps.h"
#include "rflow-mlir/Dialect/QSRIR/Transforms/Passes.h"

namespace mlir {
namespace qsrir {

#define GEN_PASS_DEF_DEADCONTAINERS
#include "rflow-mlir/Dialect/QSRIR/Transforms/Passes.h.inc"

namespace {
class DeadContainersPass : public impl::DeadContainersBase<DeadContainersPass> {
public:
  void runOnOperation() override {
    auto moduleOp = dyn_cast<mlir::ModuleOp>(getOperation());

    llvm::SmallVector<mlir::Operation*> to_erase;

    moduleOp->walk([&](mlir::qsrir::ContainerOp container_op) {
      if (mlir::SymbolTable::symbolKnownUseEmpty(container_op, moduleOp)) {
        to_erase.push_back(container_op);
      }
    });

    for (auto* op : to_erase) {
      op->erase();
    }
  }
};
} // namespace

std::unique_ptr<Pass> createDeadContainers() { return std::make_unique<DeadContainersPass>(); }

} // namespace qsrir
} // namespace mlir
