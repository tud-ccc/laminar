//
// Created by tanneberger on 5/4/26.
//

#include "rflow-mlir/Target/RFlowToReactorUC/elements/reaction.hpp"

#include "mlir/IR/BuiltinOps.h"
#include "mlir/IR/Verifier.h"

#include "llvm/Support/FormatVariadic.h"

#include <string>

auto CodeGenReaction::generate_struct(llvm::raw_ostream& stream) -> mlir::LogicalResult {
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
      stream << llvm::formatv("    {0}(Reactor_{1}, {2});\n", effect.multiport ? "LF_SCOPE_MULTIPORT" : "LF_SCOPE_PORT",
                              reactor_name_, effect.name);
      break;
    case ACTION:
      stream << llvm::formatv("    LF_SCOPE_ACTION(Reactor_{0}, {1});\n", reactor_name_, effect.name);
      break;
    case TIMER:
      stream << llvm::formatv("    LF_SCOPE_TIMER(Reactor_{0}, {1});\n", reactor_name_, effect.name);
      break;
    case STARTUP:
      stream << llvm::formatv("    LF_SCOPE_STARTUP(Reactor_{0});\n", reactor_name_);
      break;
    case SHUTDOWN:
      stream << llvm::formatv("    LF_SCOPE_SHUTDOWN(Reactor_{0});\n", reactor_name_);
      break;
    }
  };
  for (auto effect : effects_) {
    generate_scope_string(effect);
  }
  for (auto effect : sources_) {
    generate_scope_string(effect);
  }
  for (auto effect : observers_) {
    generate_scope_string(effect);
  }

  stream << "    // Start of the user code\n    ";
  if (mlir::ElementsAttr attr = reaction_op_.getSourceblockAttr()) {
    if (auto denseResource = dyn_cast<mlir::DenseResourceElementsAttr>(attr)) {
      auto blob = denseResource.getData();
      stream << llvm::StringRef(blob.data(), blob.size());
    }
  }
  stream << "\n}\n";

  stream << llvm::formatv("LF_DEFINE_REACTION_CTOR(Reactor_{0}, {1}, {2}, NULL, NULL);\n", reactor_name_,
                          reaction_name_, priority_);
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
  // sources_: what activates this reaction; register the reaction as an effect of each source.
  for (auto& input : sources_) {
    switch (input.type) {
    case PORT:
      stream << llvm::formatv("    LF_PORT_REGISTER_EFFECT(self->{0}, self->{1}, {2});\n", input.name, reaction_name_,
                              input.width);
      break;
    case ACTION:
      stream << llvm::formatv("    LF_ACTION_REGISTER_EFFECT(self->{0}, self->{1});\n", input.name, reaction_name_);
      break;
    case TIMER:
      stream << llvm::formatv("    LF_TIMER_REGISTER_EFFECT(self->{0}, self->{1});\n", input.name, reaction_name_);
      break;
    case STARTUP:
      stream << llvm::formatv("    LF_STARTUP_REGISTER_EFFECT(self->{0});\n", reaction_name_);
      break;
    case SHUTDOWN:
      stream << llvm::formatv("    LF_SHUTDOWN_REGISTER_EFFECT(self->{0});\n", reaction_name_);
      break;
    }
  }

  // effects_: what this reaction writes to — register reaction as a source of each output
  for (auto& output : effects_) {
    switch (output.type) {
    case PORT:
      stream << llvm::formatv("    LF_PORT_REGISTER_SOURCE(self->{0}, self->{1}, {2});\n", output.name, reaction_name_,
                              output.width);
      break;
    case ACTION:
      stream << llvm::formatv("    LF_ACTION_REGISTER_SOURCE(self->{0}, self->{1});\n", output.name, reaction_name_);
      break;
    default:
      break;
    }
  }

  // observers_: what this reaction reads without being activated; register as an observer.
  for (auto& observer : observers_) {
    switch (observer.type) {
    case PORT:
      stream << llvm::formatv("    LF_PORT_REGISTER_OBSERVER(self->{0}, self->{1}, {2});\n", observer.name,
                              reaction_name_, observer.width);
      break;
    case ACTION:
      stream << llvm::formatv("    LF_ACTION_REGISTER_OBSERVER(self->{0}, self->{1});\n", observer.name,
                              reaction_name_);
      break;
    case TIMER:
      stream << llvm::formatv("    LF_TIMER_REGISTER_OBSERVER(self->{0}, self->{1});\n", observer.name, reaction_name_);
      break;
    case STARTUP:
      stream << llvm::formatv("    LF_STARTUP_REGISTER_OBSERVER(self->{0});\n", reaction_name_);
      break;
    case SHUTDOWN:
      stream << llvm::formatv("    LF_SHUTDOWN_REGISTER_OBSERVER(self->{0});\n", reaction_name_);
      break;
    }
  }

  return mlir::success();
}
