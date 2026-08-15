#include "mlir/Dialect/LLVMIR/LLVMDialect.h"
#include "mlir/IR/BuiltinOps.h"
#include "mlir/Pass/Pass.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Dialect/QSRIR/IR/QSRIROps.h"
#include "rflow-mlir/Dialect/RFlow/Transforms/Passes.h"
#include "rflow-mlir/Dialect/RFlow/Transforms/RflowToQSRIR/hyperperiod.hpp"

#include "llvm/ADT/DirectedGraph.h"

#include "mlir/Pass/Pass.h"
#include "mlir/IR/BuiltinOps.h"
#include "mlir/Dialect/Func/IR/FuncOps.h"
#include "rflow-mlir/Dialect/RFlow/Transforms/RflowToQSRIR/qsrir_emitter.hpp"

namespace mlir {
namespace rflow {

#define GEN_PASS_DEF_RFLOWTOQSRIRPASS
#include "rflow-mlir/Dialect/RFlow/Transforms/Passes.h.inc"

namespace {

class RFlowToQSRIRPass : public impl::RFlowToQSRIRPassBase<RFlowToQSRIRPass> {
private:
public:
  void runOnOperation() override {
    auto moduleOp = dyn_cast<mlir::ModuleOp>(getOperation());
    std::unique_ptr<HyperperiodExplorer> hyperperiod_explorer_ = std::make_unique<HyperperiodExplorer>(&moduleOp);
    auto static_schedule = hyperperiod_explorer_->analyze();
    const std::size_t num_cores = 2;
    static_schedule.assign_cores(num_cores);
    auto emitter = QSRIREmitter(static_schedule, getContext(), num_cores);
    auto qsrir_module = emitter.emit_qsrir();
    qsrir_module.dump();
  }
};

} // namespace

std::unique_ptr<Pass> createRFlowToQSRIRPass() { return std::make_unique<RFlowToQSRIRPass>(); }

} // namespace rflow
} // namespace mlir
