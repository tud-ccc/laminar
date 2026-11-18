//
// Created by tanneberger on 5/4/26.
//

#include "rflow-mlir/Target/RFlowToReactorUC/elements/reaction.hpp"

#include "mlir/IR/BuiltinOps.h"
#include "mlir/IR/Verifier.h"

#include "llvm/Support/FormatVariadic.h"

#include <map>
#include <string>
#include <vector>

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
  for (const auto* list : {&effects_, &sources_, &observers_})
    for (const auto& input : *list)
      if (input.container.empty())
        generate_scope_string(input);
  generate_child_scopes(stream);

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
      for (const auto& path : port_paths(input))
        stream << llvm::formatv("    LF_PORT_REGISTER_EFFECT({0}, self->{1}, {2});\n", path, reaction_name_,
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
      for (const auto& path : port_paths(output))
        stream << llvm::formatv("    LF_PORT_REGISTER_SOURCE({0}, self->{1}, {2});\n", path, reaction_name_,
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
      for (const auto& path : port_paths(observer))
        stream << llvm::formatv("    LF_PORT_REGISTER_OBSERVER({0}, self->{1}, {2});\n", path, reaction_name_,
                                observer.width);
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

auto CodeGenReaction::port_paths(const ReactionInput& input) -> std::vector<std::string> {
  if (input.container.empty())
    return {"self->" + input.name};
  std::vector<std::string> paths;
  for (std::size_t k = 0; k < input.bank_width; ++k)
    paths.push_back(llvm::formatv("self->{0}[{1}].{2}", input.container, k, input.name).str());
  return paths;
}

// As lfc's UcReactionGenerator: the body sees each referenced child `c` as a
// struct `c` (an array `c[n]` for a bank) with one port pointer per
// referenced port, so `lf_set(c.in, v)` and `c.out->value` work.
void CodeGenReaction::generate_child_scopes(llvm::raw_ostream& stream) {
  std::vector<std::string> children;
  std::map<std::string, std::vector<const ReactionInput*>> ports;
  for (const auto* list : {&effects_, &sources_, &observers_})
    for (const auto& input : *list) {
      if (input.container.empty())
        continue;
      auto& seen = ports[input.container];
      if (seen.empty())
        children.push_back(input.container);
      if (llvm::none_of(seen, [&](const ReactionInput* p) { return p->name == input.name; }))
        seen.push_back(&input);
    }
  for (const auto& child : children) {
    const auto& refs = ports[child];
    const auto& first = *refs.front();
    auto type = "Reactor_" + first.container_type;
    auto bank = first.bank_width > 1;
    stream << llvm::formatv("    // Ports of child reactor `{0}`\n    struct _{1}_{0} {{\n", child, type);
    for (const auto* port : refs) {
      if (port->multiport)
        stream << llvm::formatv("        LF_MULTIPORT_PTR_INSTANCE({0}, {1}, {2});\n", type, port->name, port->width);
      else
        stream << llvm::formatv("        LF_PORT_PTR_INSTANCE({0}, {1});\n", type, port->name);
    }
    stream << "    };\n";
    std::string member = child, source = llvm::formatv("self->{0}[0]", child).str(), indent = "    ";
    if (bank) {
      stream << llvm::formatv("    struct _{1}_{0} {0}[{2}];\n    size_t {0}_width = {2};\n    (void){0}_width;\n",
                              child, type, first.bank_width);
      stream << llvm::formatv("    for (int i = 0; i < {0}; i++) {{\n", first.bank_width);
      member = child + "[i]";
      source = llvm::formatv("self->{0}[i]", child).str();
      indent = "        ";
    } else {
      stream << llvm::formatv("    struct _{1}_{0} {0};\n", child, type);
    }
    for (const auto* port : refs) {
      if (port->multiport) {
        stream << llvm::formatv("{0}{1}.{2}_width = {3};\n", indent, member, port->name, port->width);
        stream << llvm::formatv("{0}for (int j = 0; j < {1}; j++) {{\n", indent, port->width);
        stream << llvm::formatv("{0}    {1}.{2}[j] = &{3}.{2}[j];\n{0}}\n", indent, member, port->name, source);
      } else {
        stream << llvm::formatv("{0}{1}.{2} = &{3}.{2}[0];\n", indent, member, port->name, source);
      }
    }
    if (bank)
      stream << "    }\n";
    stream << llvm::formatv("    (void){0};\n", child);
  }
}
