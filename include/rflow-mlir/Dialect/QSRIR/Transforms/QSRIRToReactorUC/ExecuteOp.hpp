//
// Created by tanneberger on 8/30/26.
//

#ifndef RFLOW_MLIR_QSRIRTOREACTORUC_EXECUTEOP_HPP
#define RFLOW_MLIR_QSRIRTOREACTORUC_EXECUTEOP_HPP

#include "utility.hpp"

// qsrir.execute @fn(...)  →  EXE
//
//   {.func=execute_inst_EXE, .opcode=EXE,
//    .op1.reg=(reg_t*)(<path>.super.body),
//    .op2.reg=(reg_t*)&(<path>.super),
//    .op3.imm=0LL}
//
// The C path is derived from the callee symbol name:
//   "source_reaction0"  →  "main_reactor.source->reaction0"
class ExecuteOpUCLowering : ReactorUCLowering<mlir::qsrir::ExecuteOp> {
public:
  void emitReactorUCInstruction(mlir::qsrir::ExecuteOp op, llvm::raw_ostream& stream) override {
    auto c_path = reactionFuncNameToCPath(op.getReaction().getRootReference().getValue());
    stream << "{.func=execute_inst_EXE, .opcode=EXE, "
           << ".op1.reg=(reg_t*)(" << c_path << ".super.body), "
           << ".op2.reg=(reg_t*)&(" << c_path << ".super), "
           << ".op3.imm=0LL}";
  }
};

#endif // RFLOW_MLIR_QSRIRTOREACTORUC_EXECUTEOP_HPP
