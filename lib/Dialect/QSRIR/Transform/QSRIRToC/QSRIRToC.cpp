//
// Created by tanneberger on 8/4/26.
//

#include "mlir/Dialect/LLVMIR/LLVMDialect.h"
#include "mlir/IR/BuiltinOps.h"
#include "mlir/Pass/Pass.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Dialect/QSRIR/IR/QSRIROps.h"
#include "rflow-mlir/Dialect/QSRIR/Transforms/Passes.h"
#include "llvm/ADT/DirectedGraph.h"

#include "mlir/Pass/Pass.h"
#include "mlir/IR/BuiltinOps.h"
#include "mlir/Dialect/Func/IR/FuncOps.h"

namespace mlir {
namespace rflow {

#define GEN_PASS_DEF_QSRIRTOCPASS
#include "rflow-mlir/Dialect/QSRIR/Transforms/Passes.h.inc"

namespace {
class QSRIRToCPass : public impl::QSRIRToCPassBase<QSRIRToCPass> {
private:
public:
  void runOnOperation() override {
    auto moduleOp = dyn_cast<mlir::ModuleOp>(getOperation());
    moduleOp.dump();
  }
};

} // namespace

std::unique_ptr<Pass> createQSRIRToCPass() { return std::make_unique<QSRIRToCPass>(); }

} // namespace rflow
} // namespace mlir



