//
// Created by tanneberger on 5/4/26.
//

#include "rflow-mlir/Target/ReactorUC/elements/reaction.hpp"

#include "mlir/IR/BuiltinOps.h"
#include "mlir/IR/Verifier.h"

#include "llvm/Support/FormatVariadic.h"

#include <string>

auto CodeGenReaction::generate_struct(llvm::raw_ostream& stream) -> mlir::LogicalResult {

  // auto status = this->convert_to_c(reaction_op_.getRegion(),
  // reaction_op_.getContext(), stream); assert(status == SUCCESS);

  stream << llvm::formatv("LF_DEFINE_REACTION_STRUCT(Reactor_{0}, {1}, {2});\n", reactor_name_, reaction_name_,
                          effect_size_);
  return mlir::success();
}

auto CodeGenReaction::generate_constructor(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  stream << llvm::formatv("LF_DEFINE_REACTION_BODY(Reactor_{0}, {1})", reactor_name_, reaction_name_) << "{\n";
  stream << "    " << llvm::formatv("LF_SCOPE_SELF(Reactor_{0});\n", reactor_name_);
  stream << "    LF_SCOPE_ENV();\n";

  auto generate_scope_string = [&](ReactionInput effect) {
    switch (effect.type) {
    case PORT:
      stream << llvm::formatv("    LF_SCOPE_PORT({0}, {1});\n", reactor_name_, effect.name);
      break;
    case ACTION:
      stream << llvm::formatv("    LF_SCOPE_ACTION({0}, {1});\n", reactor_name_, effect.name);
      break;
    case TIMER:
      stream << llvm::formatv("    LF_SCOPE_TIMER({0}, {1});\n", reactor_name_, effect.name);
      break;
    case STARTUP:
      stream << llvm::formatv("    LF_SCOPE_STARTUP({0});\n", reactor_name_);
      break;
    }
  };
  for (auto effect : triggers_) {
    generate_scope_string(effect);
  }
  for (auto effect : sources_) {
    generate_scope_string(effect);
  }
  for (auto effect : observers_) {
    generate_scope_string(effect);
  }

  stream << "    // Start of the user code\n}\n";

  stream << llvm::formatv("LF_DEFINE_REACTION_CTOR(Reactor_{0}, {1}, 0, NULL, NULL);\n", reactor_name_, reaction_name_);
  return mlir::success();
}

auto CodeGenReaction::generate_instantiation(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  stream << llvm::formatv("LF_REACTION_INSTANCE(Reactor_{0}, {1});\n", reactor_name_, reaction_name_);

  return mlir::success();
}

auto CodeGenReaction::generate_initialization(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  stream << llvm::formatv("LF_INITIALIZE_REACTION(Reactor_{0}, {1}, NEVER);\n", reactor_name_, reaction_name_);
  return mlir::success();
}

auto CodeGenReaction::generate_dependencies(llvm::raw_ostream& stream) -> mlir::LogicalResult {

  for (auto input : triggers_) {
    switch (input.type) {
    case PORT:
      stream << llvm::formatv("    LF_PORT_REGISTER_EFFECT(self->{0}, self->{1}, 1);\n", input.name, reaction_name_);
      break;
    case ACTION:
      stream << llvm::formatv("    LF_ACTION_REGISTER_EFFECT(self->{0}, self->{1});\n", input.name, reaction_name_);
      break;
    case TIMER:
      stream << llvm::formatv("    LF_TIMER_REGISTER_EFFECT(self->{0}, self->{1});\n", input.name, reaction_name_);
      break;
    case STARTUP:
      stream << llvm::formatv("    LF_STARTUP_REGISTER_EFFECT(self->{0}, self->{1});\n", input.name, reaction_name_);
      break;
    }
  }

  for (auto output : sources_) {
    switch (output.type) {
    case PORT:
      stream << llvm::formatv("    LF_PORT_REGISTER_SOURCE(self->{0}, self->{1}, 1);\n", output.name, reaction_name_);
      break;
    case ACTION:
      stream << llvm::formatv("    LF_ACTION_REGISTER_SOURCE(self->{0}, self->{1});\n", output.name, reaction_name_);
      break;
    case TIMER:
      break;
    case STARTUP:
      break;
    }
  }

  return mlir::success();
}
