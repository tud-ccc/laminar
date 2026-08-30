//
// Created by tanneberger on 8/30/26.
//

#ifndef RFLOW_MLIR_QSRIRTOREACTORUC_AWAITOP_HPP
#define RFLOW_MLIR_QSRIRTOREACTORUC_AWAITOP_HPP

#include "utility.hpp"

// qsrir.await %sp  →  WU  (wait until sync counter ≥ 1)
//
//   {.func=execute_inst_WU, .opcode=WU,
//    .op1.reg=(reg_t*)&sync_<sym>, .op2.imm=1}
class AwaitOpUCLowering : ReactorUCLowering<mlir::qsrir::AwaitOp> {
public:
  void emitReactorUCInstruction(mlir::qsrir::AwaitOp op, llvm::raw_ostream& stream) override {
    auto sym = syncSymFrom(op.getSyncPoint());
    stream << "{.func=execute_inst_WU, .opcode=WU, "
           << ".op1.reg=(reg_t*)&sync_" << sym << ", "
           << ".op2.imm=1}";
  }
};

#endif // RFLOW_MLIR_QSRIRTOREACTORUC_AWAITOP_HPP
