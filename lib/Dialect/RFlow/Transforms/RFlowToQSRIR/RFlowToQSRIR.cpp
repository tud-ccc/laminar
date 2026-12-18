#include "mlir/Dialect/LLVMIR/LLVMDialect.h"
#include "mlir/Dialect/SCF/IR/SCF.h"
#include "mlir/IR/BuiltinOps.h"
#include "mlir/Pass/Pass.h"
#include "laminar/Dialect/QSRIR/IR/QSRIRBase.h"
#include "laminar/Dialect/RFlow/Transforms/Passes.h"
#include "laminar/Dialect/RFlow/Transforms/RFlowToQSRIR/rflow_analysis.hpp"
#include "laminar/Dialect/RFlow/Transforms/RFlowToQSRIR/qsrir.hpp"
#include "laminar/Dialect/RFlow/Transforms/RFlowToQSRIR/scheduler.hpp"

namespace mlir {
namespace rflow {

#define GEN_PASS_DEF_RFLOWTOQSRIRPASS
#include "laminar/Dialect/RFlow/Transforms/Passes.h.inc"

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
    auto ssfa_periodic = rsg.symbolic_execution_periodic();
    llvm::errs() << ssfa_periodic.generate_dot_file();

    auto ssfa_startup = rsg.symbolic_execution_startup();
    llvm::errs() << ssfa_startup.generate_dot_file();

    auto ssfa_shutdown = rsg.symbolic_execution_shutdown();
    llvm::errs() << ssfa_shutdown.generate_dot_file();

    // 3.) From the symbolic execution we generate the reaction firing graph
    auto rfg_init = SSFA::construct_init_rfg({&ssfa_startup, &ssfa_periodic, &ssfa_shutdown});
    auto rfg_periodic_result = ssfa_periodic.generate_rfg();
    if (mlir::failed(rfg_periodic_result)) {
      signalPassFailure();
      return;
    }
    auto& rfg_periodic = *rfg_periodic_result;
    auto rfg_startup_result = ssfa_startup.generate_rfg();
    if (mlir::failed(rfg_startup_result)) {
      signalPassFailure();
      return;
    }
    auto& rfg_startup = *rfg_startup_result;
    auto rfg_shutdown_result = ssfa_shutdown.generate_rfg();
    if (mlir::failed(rfg_shutdown_result)) {
      signalPassFailure();
      return;
    }
    auto& rfg_shutdown = *rfg_shutdown_result;

    // 4.) Now the perform dag scheduling on this graph, assigning cores to the the reactions
    std::unique_ptr<RFGScheduler> sched;
    if (scheduler == "load-filling")
      sched = std::make_unique<LoadFillingScheduler>(cores);
    else if (scheduler == "greedy")
      sched = std::make_unique<GreedyScheduler>(cores);
    else if (scheduler == "external") {
      if (external_scheduler.empty()) {
        llvm::errs() << "scheduler=external requires --external-scheduler=<path>\n";
        signalPassFailure();
        return;
      }
      sched = std::make_unique<ExternalScheduler>(cores, external_scheduler);
    } else {
      llvm::errs() << "unknown scheduler: " << scheduler << " (expected: greedy | load-filling | external)\n";
      signalPassFailure();
      return;
    }
    if (!sched->schedule_all(rfg_init, rfg_startup, rfg_periodic, rfg_shutdown, ssfa_periodic.get_hyperperiod())) {
      signalPassFailure();
      return;
    }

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
