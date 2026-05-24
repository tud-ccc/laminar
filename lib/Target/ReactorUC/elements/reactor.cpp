//
// Created by tanneberger on 5/4/26.
//

#include "rflow-mlir/Target/ReactorUC/elements/reactor.hpp"

#include "rflow-mlir/Target/ReactorUC/elements/action.hpp"
#include "rflow-mlir/Target/ReactorUC/elements/reaction.hpp"

#include "llvm/ADT/TypeSwitch.h"

#include <format>
#include <ios>
#include <iostream>
#include <llvm/IR/Type.h>

auto CodeGenReactor::generate_struct(llvm::raw_ostream& stream) -> code_gen_status {

    for (auto& x : reactor_op_.getOps()) {
        llvm::TypeSwitch<mlir::Operation*>(&x)
          .Case<mlir::rflow::ActionOp>([&](mlir::rflow::ActionOp action_op) {
              auto action_code_gen = CodeGenAction(action_op);
              code_gen_status status = action_code_gen.generate_struct(stream);
              assert(status == SUCCESS);
          })
          .Case<mlir::rflow::ReactionOp>([&](mlir::rflow::ReactionOp reaction_op) {
              auto reaction_code_gen = CodeGenReaction(reaction_op);
              code_gen_status status = reaction_code_gen.generate_struct(stream);
              assert(status == SUCCESS);
          })
          .Default([&](mlir::Operation* op) {
              auto name = op->getName();
              std::cout << "not handeling: " << name.getStringRef().str() << std::endl;;
              // Fallback
          });
    }
    return SUCCESS;
}

auto CodeGenReactor::generate_constructor(llvm::raw_ostream& stream) -> code_gen_status {
    stream << "LF_TIMER_GENERATE_CTOR";
    return SUCCESS;
}

auto CodeGenReactor::generate_instantiation(llvm::raw_ostream& stream) -> code_gen_status {
    stream << "LF_TIMER_INSTANTIATION";
    return SUCCESS;
}

auto CodeGenReactor::generate_initialization(llvm::raw_ostream& stream) -> code_gen_status {
    stream << "LF_TIMER_INITIALIZATION";
    return SUCCESS;
}

