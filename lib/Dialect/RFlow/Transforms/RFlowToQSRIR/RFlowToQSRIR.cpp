#include "mlir/Dialect/LLVMIR/LLVMDialect.h"
#include "mlir/Dialect/SCF/IR/SCF.h"
#include "mlir/IR/BuiltinOps.h"
#include "mlir/Pass/Pass.h"
#include "rflow-mlir/Dialect/QSRIR/IR/QSRIRBase.h"
#include "rflow-mlir/Dialect/RFlow/Transforms/Passes.h"
#include "rflow-mlir/Dialect/RFlow/Transforms/RFlowToQSRIR/hyperperiod.hpp"
#include "rflow-mlir/Dialect/RFlow/Transforms/RFlowToQSRIR/qsrir_emitter.hpp"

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
    constexpr std::size_t num_cores = 2;
    static_schedule.assign_cores(num_cores);
    llvm::errs() << static_schedule.generate_dot_file();
    auto emitter = QSRIREmitter(static_schedule, getContext(), num_cores);
    auto qsrir_module = emitter.emit_qsrir();

    moduleOp.getBody()->clear();
    moduleOp.getBody()->getOperations().splice(moduleOp.getBody()->end(), qsrir_module.getBody()->getOperations());
  }
};

} // namespace

std::unique_ptr<Pass> createRFlowToQSRIRPass() { return std::make_unique<RFlowToQSRIRPass>(); }

} // namespace rflow
} // namespace mlir
