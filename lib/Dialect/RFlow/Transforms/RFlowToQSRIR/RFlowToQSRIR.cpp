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
private:
public:
  void runOnOperation() override {
    auto moduleOp = dyn_cast<mlir::ModuleOp>(getOperation());

    // 1.) converting the raw rflow program description into the reactor structure graph
    std::unique_ptr<RFlowToRSG> rflow_analysis = std::make_unique<RFlowToRSG>(&moduleOp);
    auto rsg = rflow_analysis->analyze();
    llvm::errs() << rsg.generate_dot_file();

    // 2.) next we perform the symbolic execution using the reactor structure graph
    auto ssfa = rsg.simulate();
    llvm::errs() << ssfa.generate_dot_file();

    // 3.) From the symbolic execution we generate the reaction firing graph
    auto rfg = ssfa.generate_static_schedule();
    constexpr std::size_t num_cores = 2;

    // 4.) Now the perform dag scheduling on this graph, assigning cores to the the reactions
    rfg.assign_cores(num_cores);
    llvm::errs() << rfg.generate_dot_file();

    // 5.) lastly we emit qsrir instruction that implement that reaction firing graph
    auto emitter = QSRIREmitter(rfg, getContext(), num_cores);
    auto qsrir_module = emitter.emit_qsrir();

    moduleOp.getBody()->clear();
    moduleOp.getBody()->getOperations().splice(moduleOp.getBody()->end(), qsrir_module.getBody()->getOperations());
  }
};

} // namespace

std::unique_ptr<Pass> createRFlowToQSRIRPass() { return std::make_unique<RFlowToQSRIRPass>(); }

} // namespace rflow
} // namespace mlir
