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
  void runOnOperation() override {}
};
} // namespace

std::unique_ptr<Pass> createDeadContainers() { return std::make_unique<DeadContainersPass>(); }

} // namespace qsrir
} // namespace mlir
