//
// Created by tanneberger on 8/30/26.
//

#ifndef RFLOW_MLIR_QSRIRTOREACTORUC_SIGNALOP_HPP
#define RFLOW_MLIR_QSRIRTOREACTORUC_SIGNALOP_HPP

#include "utility.hpp"

// qsrir.signal %sp  →  ADDI (increment sync counter by 1)
//
//   {.func=execute_inst_ADDI, .opcode=ADDI,
//    .op1.reg=(reg_t*)&sync_<sym>,
//    .op2.reg=(reg_t*)&sync_<sym>,
//    .op3.imm=1LL}
class SignalOpUCLowering : ReactorUCLowering<mlir::qsrir::SignalOp> {
public:
  void emitReactorUCInstruction(mlir::qsrir::SignalOp op, llvm::raw_ostream& stream) override {
    auto sym = syncSymFrom(op.getSyncPoint());
    stream << "{.func=execute_inst_ADDI, .opcode=ADDI, "
           << ".op1.reg=(reg_t*)&sync_" << sym << ", "
           << ".op2.reg=(reg_t*)&sync_" << sym << ", "
           << ".op3.imm=1LL}";
  }
};

#endif // RFLOW_MLIR_QSRIRTOREACTORUC_SIGNALOP_HPP
