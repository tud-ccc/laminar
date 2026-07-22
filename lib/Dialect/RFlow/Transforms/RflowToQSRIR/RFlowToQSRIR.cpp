#include "mlir/IR/BuiltinOps.h"
#include "mlir/Pass/Pass.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Dialect/QSRIR/IR/QSRIROps.h"
#include "rflow-mlir/Dialect/RFlow/Transforms/Passes.h"
#include "llvm/ADT/DirectedGraph.h"

namespace mlir {
namespace rflow {

#define GEN_PASS_DEF_RFLOWTOQSRIRPASS
#include "rflow-mlir/Dialect/RFlow/Transforms/Passes.h.inc"

namespace {

class RFlowToQSRIRPass : public impl::RFlowToQSRIRPassBase<RFlowToQSRIRPass> {
public:
  void runOnOperation() override {
    auto moduleOp = getOperation();

    moduleOp->walk([&](Operation *op) {
      // TODO: Implement the conversion logic from RFlow to QSRIR.
    });
  }
};

} // namespace

std::unique_ptr<Pass> createRFlowToQSRIRPass() {
  return std::make_unique<RFlowToQSRIRPass>();
}

} // namespace rflow
} // namespace mlir
