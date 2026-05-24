//
// Created by tanneberger on 5/4/26.
//

#include "rflow-mlir/Target/ReactorUC/elements/reactor.hpp"

#include "rflow-mlir/Target/ReactorUC/elements/action.hpp"
#include "rflow-mlir/Target/ReactorUC/elements/input.hpp"
#include "rflow-mlir/Target/ReactorUC/elements/reaction.hpp"

#include "llvm/ADT/TypeSwitch.h"

#include <format>
#include <ios>
#include <iostream>
#include <llvm/IR/Type.h>

auto CodeGenReactor::generate_struct(llvm::raw_ostream& stream) -> code_gen_status {
    for (auto& operation : reactor_op_.getOps()) {
        llvm::TypeSwitch<mlir::Operation*>(&operation)
          .Case<mlir::rflow::ActionOp>([&](mlir::rflow::ActionOp action_op) {
              auto action_code_gen = CodeGenAction(action_op);
              code_gen_status status = action_code_gen.generate_struct(stream);
              assert(status == SUCCESS);
          })
          .Case<mlir::rflow::ReactionOp>([&](mlir::rflow::ReactionOp reaction_op) {
              auto reaction_code_gen = CodeGenReaction(reaction_op);
              code_gen_status status = reaction_code_gen.generate_struct(stream);
              assert(status == SUCCESS);
          }).Case<mlir::rflow::InputOp>([&](mlir::rflow::InputOp input_op) {
              auto input_code_gen = CodeGenInput(input_op);
              code_gen_status status = input_code_gen.generate_struct(stream);
              assert(status == SUCCESS);
          })
          .Default([&](mlir::Operation* op) {
              auto name = op->getName();
              //std::cout << "not handeling: " << name.getStringRef().str() << std::endl;;
              // Fallback
          });
    }
    return SUCCESS;
}

auto CodeGenReactor::generate_constructor(llvm::raw_ostream& stream) -> code_gen_status {
    for (auto& operation : reactor_op_.getOps()) {
        llvm::TypeSwitch<mlir::Operation*>(&operation)
          .Case<mlir::rflow::ActionOp>([&](mlir::rflow::ActionOp action_op) {
              auto action_code_gen = CodeGenAction(action_op);
              code_gen_status status = action_code_gen.generate_constructor(stream);
              assert(status == SUCCESS);
          })
          .Case<mlir::rflow::ReactionOp>([&](mlir::rflow::ReactionOp reaction_op) {
              auto reaction_code_gen = CodeGenReaction(reaction_op);
              code_gen_status status = reaction_code_gen.generate_constructor(stream);
              assert(status == SUCCESS);
          }).Case<mlir::rflow::InputOp>([&](mlir::rflow::InputOp input_op) {
              auto input_code_gen = CodeGenInput(input_op);
              code_gen_status status = input_code_gen.generate_constructor(stream);
              assert(status == SUCCESS);
          })
          .Default([&](mlir::Operation* op) {
              auto name = op->getName();
              //std::cout << "not handeling: " << name.getStringRef().str() << std::endl;;
              // Fallback
          });
    }
    return SUCCESS;
}

auto CodeGenReactor::generate_instantiation(llvm::raw_ostream& stream) -> code_gen_status {
    stream << std::format("typedef struct {}", reactor_name_) << " {";
    for (auto& operation : reactor_op_.getOps()) {
        llvm::TypeSwitch<mlir::Operation*>(&operation)
          .Case<mlir::rflow::ActionOp>([&](mlir::rflow::ActionOp action_op) {
              auto action_code_gen = CodeGenAction(action_op);
              code_gen_status status = action_code_gen.generate_instantiation(stream);
              assert(status == SUCCESS);
          })
          .Case<mlir::rflow::ReactionOp>([&](mlir::rflow::ReactionOp reaction_op) {
              auto reaction_code_gen = CodeGenReaction(reaction_op);
              code_gen_status status = reaction_code_gen.generate_instantiation(stream);
              assert(status == SUCCESS);
          }).Case<mlir::rflow::InputOp>([&](mlir::rflow::InputOp input_op) {
              auto input_code_gen = CodeGenInput(input_op);
              code_gen_status status = input_code_gen.generate_instantiation(stream);
              assert(status == SUCCESS);
          })
          .Default([&](mlir::Operation* op) {
              auto name = op->getName();
              //std::cout << "not handeling: " << name.getStringRef().str() << std::endl;;
              // Fallback
          });
    }
    return SUCCESS;
}

auto CodeGenReactor::generate_initialization(llvm::raw_ostream& stream) -> code_gen_status {
    for (auto& operation : reactor_op_.getOps()) {
        llvm::TypeSwitch<mlir::Operation*>(&operation)
          .Case<mlir::rflow::ActionOp>([&](mlir::rflow::ActionOp action_op) {
              auto action_code_gen = CodeGenAction(action_op);
              code_gen_status status = action_code_gen.generate_initialization(stream);
              assert(status == SUCCESS);
          })
          .Case<mlir::rflow::ReactionOp>([&](mlir::rflow::ReactionOp reaction_op) {
              auto reaction_code_gen = CodeGenReaction(reaction_op);
              code_gen_status status = reaction_code_gen.generate_initialization(stream);
              assert(status == SUCCESS);
          }).Case<mlir::rflow::InputOp>([&](mlir::rflow::InputOp input_op) {
              auto input_code_gen = CodeGenInput(input_op);
              code_gen_status status = input_code_gen.generate_initialization(stream);
              assert(status == SUCCESS);
          })
          .Default([&](mlir::Operation* op) {
              auto name = op->getName();
              //std::cout << "not handeling: " << name.getStringRef().str() << std::endl;;
              // Fallback
          });
    }
    return SUCCESS;
}

