#include "mlir/Dialect/Func/IR/FuncOps.h"
#include "mlir/Dialect/LLVMIR/LLVMDialect.h"
#include "mlir/IR/BuiltinOps.h"
#include "mlir/Pass/Pass.h"
#include "rflow-mlir/Dialect/QSRIR/IR/QSRIROps.h"
#include "rflow-mlir/Dialect/QSRIR/Transforms/Passes.h"

namespace mlir {
namespace qsrir {

#define GEN_PASS_DEF_SIGNALBEFOREAWAIT
#include "rflow-mlir/Dialect/QSRIR/Transforms/Passes.h.inc"

namespace {

class SignalBeforeAwaitPass : public impl::SignalBeforeAwaitBase<SignalBeforeAwaitPass> {

  std::map<mlir::Operation*, mlir::Block*> block_map;

public:
  void runOnOperation() override {
    auto moduleOp = dyn_cast<mlir::ModuleOp>(getOperation());
    llvm::errs() << "\n====Signal Before Await ===========\n";
    moduleOp->walk([&](mlir::func::FuncOp func_op) {
      //func_op.dump();
      llvm::errs() << func_op.getSymName() << "\n";
      llvm::errs() << "\n\n\n\n\n\n\n\n";
      if (!func_op.getSymName().contains("schedule")) {
        return;
      }
      for (auto& op : func_op.getBody().front()) {
        if (auto await_op = dyn_cast<qsrir::AwaitOp>(&op)) {
          await_op->getOperand(0).dump();
          await_op->dump();
        } else if (auto signal_op = dyn_cast<qsrir::SignalOp>(&op)) {
          //(void)signal_op;
          signal_op->dump();
        }
      }
    });
  }
};

} // namespace

std::unique_ptr<Pass> createSignalBeforeAwait() { return std::make_unique<SignalBeforeAwaitPass>(); }

} // namespace qsrir
} // namespace mlir
