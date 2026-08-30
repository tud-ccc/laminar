//
// Created by tanneberger on 8/29/26.
//

#include "rflow-mlir/Dialect/QSRIR/Transforms/QSRIRToReactorUC/AwaitOp.hpp"
#include "rflow-mlir/Dialect/QSRIR/Transforms/QSRIRToReactorUC/DelayUntilOp.hpp"
#include "rflow-mlir/Dialect/QSRIR/Transforms/QSRIRToReactorUC/ExecuteOp.hpp"
#include "rflow-mlir/Dialect/QSRIR/Transforms/QSRIRToReactorUC/SignalOp.hpp"

#include "mlir/Dialect/Arith/IR/Arith.h"
#include "mlir/Dialect/Func/IR/FuncOps.h"
#include "mlir/Dialect/SCF/IR/SCF.h"
#include "mlir/IR/BuiltinOps.h"
#include "mlir/Pass/Pass.h"
#include "rflow-mlir/Dialect/QSRIR/IR/QSRIROps.h"

namespace mlir {
namespace qsrir {

#define GEN_PASS_DEF_QSRIRTOREACTORUC
#include "rflow-mlir/Dialect/QSRIR/Transforms/Passes.h.inc"

namespace {

// ─── Helpers ──────────────────────────────────────────────────────────────────

// True if val is a compile-time non-zero (i.e. a timer/unconditional trigger).
static bool isConstantTrue(mlir::Value val) {
  auto c = foldToConstant(val);
  return c.has_value() && *c != 0;
}

// C expression for the "is_present" flag of the container checked by an
// IsSomeOp.  Produces "container_<sym>_flag" as a placeholder; the user can
// substitute the actual port path (e.g. main_reactor.src->out->super.super.is_present).
static std::string containerFlagRef(mlir::Value val) {
  if (auto is_some = val.getDefiningOp<mlir::qsrir::IsSomeOp>())
    return "container_" + is_some.getContainer().str() + "_flag";
  return "unknown_flag";
}

// ─── Instruction counting (pass 1) ────────────────────────────────────────────

static size_t countRegion(mlir::Region& region);

static size_t countOp(mlir::Operation* op) {
  // Zero-instruction ops (values resolved statically or by surrounding logic)
  if (isa<mlir::arith::ConstantOp, mlir::arith::AddIOp, mlir::qsrir::GetSyncPointOp, mlir::qsrir::GetContainerOp,
          mlir::qsrir::IsSomeOp, mlir::qsrir::NeedsExecutionOp, mlir::scf::YieldOp>(op))
    return 0;

  // Single-instruction ops
  if (isa<mlir::qsrir::AwaitOp, mlir::qsrir::SignalOp, mlir::qsrir::ExecuteOp, mlir::qsrir::DelayUntilOp,
          mlir::func::ReturnOp>(op))
    return 1;

  if (auto if_op = dyn_cast<mlir::scf::IfOp>(op)) {
    size_t body = countRegion(if_op.getThenRegion());
    auto* cond_def = if_op.getCondition().getDefiningOp();
    if (auto needs_exec = dyn_cast_or_null<mlir::qsrir::NeedsExecutionOp>(cond_def)) {
      // Filter out constant-true args (timer triggers need no BEQ)
      size_t data_args = 0;
      for (auto arg : needs_exec.getBoolArgs())
        if (!isConstantTrue(arg))
          data_args++;
      if (data_args == 0)
        return body; // unconditional — no branch
      if (data_args == 1)
        return 1 + body;           // BEQ + body
      return data_args + 1 + body; // N×BNE + JAL + body
    }
    return 1 + body; // generic BEQ + body
  }

  return 0;
}

static size_t countRegion(mlir::Region& region) {
  size_t n = 0;
  for (auto& block : region)
    for (auto& op : block)
      n += countOp(&op);
  return n;
}

// ─── Instruction emission (pass 2) ────────────────────────────────────────────

static void emitRegion(mlir::Region& region, std::vector<std::string>& instrs);

static void emitOp(mlir::Operation* op, std::vector<std::string>& instrs) {
  // Skip zero-instruction ops
  if (isa<mlir::arith::ConstantOp, mlir::arith::AddIOp, mlir::qsrir::GetSyncPointOp, mlir::qsrir::GetContainerOp,
          mlir::qsrir::IsSomeOp, mlir::qsrir::NeedsExecutionOp, mlir::scf::YieldOp>(op))
    return;

  std::string text;
  llvm::raw_string_ostream s(text);

  if (auto await_op = dyn_cast<mlir::qsrir::AwaitOp>(op)) {
    AwaitOpUCLowering{}.emitReactorUCInstruction(await_op, s);
    instrs.push_back(text);
    return;
  }

  if (auto signal_op = dyn_cast<mlir::qsrir::SignalOp>(op)) {
    SignalOpUCLowering{}.emitReactorUCInstruction(signal_op, s);
    instrs.push_back(text);
    return;
  }

  if (auto execute_op = dyn_cast<mlir::qsrir::ExecuteOp>(op)) {
    ExecuteOpUCLowering{}.emitReactorUCInstruction(execute_op, s);
    instrs.push_back(text);
    return;
  }

  if (auto du_op = dyn_cast<mlir::qsrir::DelayUntilOp>(op)) {
    DelayUntilOpUCLowering{}.emitReactorUCInstruction(du_op, s);
    instrs.push_back(text);
    return;
  }

  if (isa<mlir::func::ReturnOp>(op)) {
    instrs.push_back("{.func=execute_inst_STP, .opcode=STP}");
    return;
  }

  if (auto if_op = dyn_cast<mlir::scf::IfOp>(op)) {
    size_t current_idx = instrs.size();
    size_t body_count = countRegion(if_op.getThenRegion());

    auto* cond_def = if_op.getCondition().getDefiningOp();
    if (auto needs_exec = dyn_cast_or_null<mlir::qsrir::NeedsExecutionOp>(cond_def)) {
      // Partition args: data conditions vs. constant-true (timer) conditions
      llvm::SmallVector<mlir::Value> data_args;
      for (auto arg : needs_exec.getBoolArgs())
        if (!isConstantTrue(arg))
          data_args.push_back(arg);

      if (data_args.empty()) {
        // Unconditional (timer-only or no inputs): always execute
        emitRegion(if_op.getThenRegion(), instrs);
        return;
      }

      if (data_args.size() == 1) {
        // Single condition: BEQ — skip body if flag == 0
        size_t skip = current_idx + 1 + body_count;
        std::string beq;
        llvm::raw_string_ostream bs(beq);
        bs << "{.func=execute_inst_BEQ, .opcode=BEQ, "
           << ".op1.reg=(reg_t*)&" << containerFlagRef(data_args[0]) << ", "
           << ".op2.reg=(reg_t*)&state_zero, "
           << ".op3.imm=" << skip << "}";
        instrs.push_back(beq);
        emitRegion(if_op.getThenRegion(), instrs);
        return;
      }

      // Multiple conditions (OR semantics):
      //   BNE flag_i, zero, execute_target  — jump to body if any flag set
      //   JAL zero, skip_target             — none set, skip body
      //   <body>
      size_t execute_target = current_idx + data_args.size() + 1; // after BNEs + JAL
      size_t skip_target = execute_target + body_count;
      for (auto arg : data_args) {
        std::string bne;
        llvm::raw_string_ostream bs(bne);
        bs << "{.func=execute_inst_BNE, .opcode=BNE, "
           << ".op1.reg=(reg_t*)&" << containerFlagRef(arg) << ", "
           << ".op2.reg=(reg_t*)&state_zero, "
           << ".op3.imm=" << execute_target << "}";
        instrs.push_back(bne);
      }
      {
        std::string jal;
        llvm::raw_string_ostream js(jal);
        js << "{.func=execute_inst_JAL, .opcode=JAL, "
           << ".op1.reg=(reg_t*)&state_zero, "
           << ".op2.imm=" << skip_target << ", "
           << ".op3.imm=0}";
        instrs.push_back(jal);
      }
      emitRegion(if_op.getThenRegion(), instrs);
      return;
    }

    // Generic fallback: BEQ on a raw i1 condition
    size_t skip = current_idx + 1 + body_count;
    s << "{.func=execute_inst_BEQ, .opcode=BEQ, "
      << ".op1.reg=(reg_t*)&generic_condition, "
      << ".op2.reg=(reg_t*)&state_zero, "
      << ".op3.imm=" << skip << "}";
    instrs.push_back(text);
    emitRegion(if_op.getThenRegion(), instrs);
  }
}

static void emitRegion(mlir::Region& region, std::vector<std::string>& instrs) {
  for (auto& block : region)
    for (auto& op : block)
      emitOp(&op, instrs);
}

// ─── Pass ─────────────────────────────────────────────────────────────────────

class QSRIRToReactorUCPass : public impl::QSRIRToReactorUCBase<QSRIRToReactorUCPass> {
public:
  void runOnOperation() override {
    auto module_op = dyn_cast<mlir::ModuleOp>(getOperation());

    module_op->walk([&](mlir::func::FuncOp func_op) {
      if (!func_op.getName().starts_with("schedule_"))
        return;

      std::vector<std::string> instrs;

      // Preamble: snapshot the physical start time into a register so that
      // subsequent DU instructions can use it as the base timepoint.
      instrs.push_back("{.func=execute_inst_ADDI, .opcode=ADDI, "
                       ".op1.reg=(reg_t*)&start_time, "
                       ".op2.reg=(reg_t*)&(state->start_time), "
                       ".op3.imm=0LL}");

      emitRegion(func_op.getBody(), instrs);

      llvm::outs() << "inst_t " << func_op.getName() << "[] = {\n";
      for (size_t i = 0; i < instrs.size(); i++)
        llvm::outs() << "  /* " << i << " */ " << instrs[i] << ",\n";
      llvm::outs() << "};\n\n";
    });
  }
};

} // namespace

std::unique_ptr<Pass> createQSRIRToReactorUCPass() { return std::make_unique<QSRIRToReactorUCPass>(); }

} // namespace qsrir
} // namespace mlir
