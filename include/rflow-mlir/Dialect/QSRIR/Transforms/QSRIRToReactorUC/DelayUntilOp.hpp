//
// Created by tanneberger on 8/30/26.
//

#ifndef RFLOW_MLIR_QSRIRTOREACTORUC_DELAYUNTILOP_HPP
#define RFLOW_MLIR_QSRIRTOREACTORUC_DELAYUNTILOP_HPP

#include "utility.hpp"

// qsrir.delay_until %time_val, %offset  →  DU
//
// Both operands are compile-time constants in the schedule functions.
// The absolute logical time = time_val + offset (folded statically).
//
//   {.func=execute_inst_DU, .opcode=DU,
//    .op1.reg=(reg_t*)&start_time,
//    .op2.imm=<abs_ns>LL,
//    .op3.imm=0LL}
//
// DU waits until: physical_time >= start_time + abs_ns
// where start_time is loaded into a register in the schedule preamble.
class DelayUntilOpUCLowering : ReactorUCLowering<mlir::qsrir::DelayUntilOp> {
public:
  void emitReactorUCInstruction(mlir::qsrir::DelayUntilOp op, llvm::raw_ostream& stream) override {
    int64_t abs_ns = 0;
    if (auto t = foldToConstant(op.getTimeVal()))
      abs_ns += *t;
    if (auto off = foldToConstant(op.getOffset()))
      abs_ns += *off;
    stream << "{.func=execute_inst_DU, .opcode=DU, "
           << ".op1.reg=(reg_t*)&start_time, "
           << ".op2.imm=" << abs_ns << "LL, "
           << ".op3.imm=0LL}";
  }
};

#endif // RFLOW_MLIR_QSRIRTOREACTORUC_DELAYUNTILOP_HPP
