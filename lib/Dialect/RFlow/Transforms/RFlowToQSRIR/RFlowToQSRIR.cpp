#include "mlir/Dialect/LLVMIR/LLVMDialect.h"
#include "mlir/Dialect/SCF/IR/SCF.h"
#include "mlir/IR/BuiltinOps.h"
#include "mlir/Pass/Pass.h"
#include "rflow-mlir/Dialect/QSRIR/IR/QSRIRBase.h"
#include "rflow-mlir/Dialect/RFlow/Transforms/Passes.h"
#include "rflow-mlir/Dialect/RFlow/Transforms/RFlowToQSRIR/rflow_analysis.hpp"
#include "rflow-mlir/Dialect/RFlow/Transforms/RFlowToQSRIR/qsrir.hpp"

namespace mlir {
namespace rflow {

#define GEN_PASS_DEF_RFLOWTOQSRIRPASS
#include "rflow-mlir/Dialect/RFlow/Transforms/Passes.h.inc"

namespace {

class RFlowToQSRIRPass : public impl::RFlowToQSRIRPassBase<RFlowToQSRIRPass> {
public:
  using impl::RFlowToQSRIRPassBase<RFlowToQSRIRPass>::RFlowToQSRIRPassBase;

  void runOnOperation() override {
    auto moduleOp = dyn_cast<mlir::ModuleOp>(getOperation());

    // 1.) converting the raw rflow program description into the reactor structure graph
    std::unique_ptr<RFlowToRSG> rflow_analysis = std::make_unique<RFlowToRSG>(&moduleOp);
    auto rsg = rflow_analysis->analyze();
    llvm::errs() << rsg.generate_dot_file();

    // 2.) next we perform the symbolic execution using the reactor structure graph
    // Periodic must run first: its hyperperiod and offset are stored in the RSG
    // and needed by startup (to know how long to extend) and shutdown (for seeding).
    auto ssfa_periodic = rsg.simulate_periodic();
    llvm::errs() << ssfa_periodic.generate_dot_file();

    auto ssfa_startup = rsg.simulate_startup();
    llvm::errs() << ssfa_startup.generate_dot_file();

    auto ssfa_shutdown = rsg.simulate_shutdown();
    llvm::errs() << ssfa_shutdown.generate_dot_file();

    // 3.) From the symbolic execution we generate the reaction firing graph
    auto rfg_init = ssfa_periodic.generate_init_schedule();
    auto rfg_periodic = ssfa_periodic.generate_static_schedule();
    auto rfg_startup = ssfa_startup.generate_static_schedule();
    auto rfg_shutdown = ssfa_shutdown.generate_static_schedule();

    // 4.) Now the perform dag scheduling on this graph, assigning cores to the the reactions
    rfg_init.assign_cores(cores);
    rfg_startup.assign_cores(cores);
    rfg_periodic.assign_cores(cores);
    rfg_shutdown.assign_cores(cores);

    llvm::errs() << rfg_init.generate_dot_file();
    llvm::errs() << rfg_startup.generate_dot_file();
    llvm::errs() << rfg_periodic.generate_dot_file();
    llvm::errs() << rfg_shutdown.generate_dot_file();

    // 5.) lastly we emit qsrir instruction that implement that reaction firing graph
    auto emitter = QSRIREmitter(rfg_init, rfg_startup, rfg_periodic, rfg_shutdown, getContext(), cores, moduleOp);
    auto qsrir_module = emitter.emit_qsrir();

    moduleOp.getBody()->clear();
    moduleOp.getBody()->getOperations().splice(moduleOp.getBody()->end(), qsrir_module.getBody()->getOperations());
  }
};

} // namespace

std::unique_ptr<Pass> createRFlowToQSRIRPass() { return std::make_unique<RFlowToQSRIRPass>(); }

std::unique_ptr<Pass> createRFlowToQSRIRPass(RFlowToQSRIRPassOptions options) {
  return std::make_unique<RFlowToQSRIRPass>(std::move(options));
}

} // namespace rflow
} // namespace mlir
