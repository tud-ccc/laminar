//
// Created by tanneberger on 5/4/26.
//

#include "rflow-mlir/Target/RFlowToReactorUC/elements/reactor.hpp"

#include "mlir/Dialect/Arith/IR/Arith.h"

#include "llvm/ADT/TypeSwitch.h"
#include "llvm/Support/Debug.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/FormatVariadic.h"
#include "llvm/Support/raw_ostream.h"
#include <llvm/ADT/STLExtras.h>
#include <mlir/IR/BuiltinAttributeInterfaces.h>
#include <mlir/IR/BuiltinTypeInterfaces.h>
#include <mlir/IR/BuiltinTypes.h>
// #include "clang/Format/Format.h"
// #include "clang/Tooling/Core/Replacement.h"
#include <string>
#include <set>
#include <tuple>
#define DEBUG_TYPE "rflow-codegen"

auto CodeGenReactor::analyze() -> mlir::LogicalResult {
  auto parameterNames = reactor_op_.getParameterNames();
  auto parameterTypes = reactor_op_.getParametertypes();
  for (auto [nameAttr, typeAttr] : llvm::zip_equal(parameterNames, parameterTypes)) {
    auto name = mlir::cast<mlir::StringAttr>(nameAttr).getValue().str();
    auto type = mlir::cast<mlir::TypeAttr>(typeAttr).getValue();
    parameter_generators_.push_back(std::make_unique<CodeGenParameter>(rflow_context_, name, to_c_type(type), name));
  }

  // Ports are block arguments, not ops — collect them directly.
  for (auto& port : reactor_op_.getInputPorts())
    input_generators_.push_back(std::make_unique<CodeGenInput>(port, reactor_op_, rflow_context_));
  for (auto& port : reactor_op_.getOutputPorts())
    output_generators_.push_back(std::make_unique<CodeGenOutput>(port, reactor_op_, rflow_context_));

  for (auto& operation : reactor_op_.getOps()) {
    llvm::TypeSwitch<mlir::Operation*>(&operation)
        .Case<mlir::rflow::ActionOp>(
            [&](auto op) { action_generators_.push_back(std::make_unique<CodeGenAction>(op, rflow_context_)); })
        .Case<mlir::rflow::TimerOp>([&](auto op) {
          timer_generators_.push_back(std::make_unique<CodeGenTimer>(op, instance_op_, rflow_context_));
        })
        .Case<mlir::rflow::ReactionOp>(
            [&](auto op) { reaction_generators_.push_back(std::make_unique<CodeGenReaction>(op, rflow_context_)); })
        .Case<mlir::rflow::StateOp>([&](auto op) {
          state_generators_.push_back(std::make_unique<CodeGenState>(op, instance_op_, rflow_context_));
        })
        .Case<mlir::rflow::StartupOp>(
            [&](auto op) { startup_generators_.push_back(std::make_unique<CodeGenStartup>(op, rflow_context_)); })
        .Case<mlir::rflow::ShutdownOp>(
            [&](auto op) { shutdown_generators_.push_back(std::make_unique<CodeGenShutdown>(op, rflow_context_)); })
        .Case<mlir::rflow::InstanceOp>([&](auto op) {
          instance_generators_.push_back(std::make_unique<CodeGenInstance>(op, rflow_context_, base_path_));
        })
        .Case<mlir::rflow::ConnectOp>(
            [&](auto op) { connect_generators_.push_back(std::make_unique<CodeGenConnect>(op, rflow_context_)); })
        .Case<mlir::rflow::ParameterOp>([](auto) { (void)0; })
        .Case<mlir::arith::ConstantOp>([](auto) { (void)0; })
        .Default([&](mlir::Operation* op) {
          op->emitWarning("unhandled op in reactor body: '") << op->getName().getStringRef() << "'";
        });
  }

  return mlir::success();
}

auto CodeGenReactor::generate_struct(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  std::string comp_structs, reactor_struct;
  comp_structs.reserve(400);
  reactor_struct.reserve(400);
  llvm::raw_string_ostream comp_os(comp_structs), reactor_os(reactor_struct);
  std::size_t num_reactions = 0, num_triggers = 0, num_children = 0;

  reactor_os << "typedef struct {\n";
  reactor_os << "    Reactor super;\n\n";

  for (auto& gen : instance_generators_) {
    RETURN_IF_FAILED(gen->generate_struct(comp_os));
    reactor_os << "    ";
    RETURN_IF_FAILED(gen->generate_instantiation(reactor_os));
    num_children += gen->get_bank_width();
  }
  for (auto& gen : startup_generators_) {
    RETURN_IF_FAILED(gen->generate_struct(comp_os));
    reactor_os << "    ";
    RETURN_IF_FAILED(gen->generate_instantiation(reactor_os));
    num_triggers++;
  }
  for (auto& gen : shutdown_generators_) {
    RETURN_IF_FAILED(gen->generate_struct(comp_os));
    reactor_os << "    ";
    RETURN_IF_FAILED(gen->generate_instantiation(reactor_os));
    num_triggers++;
  }
  for (auto& gen : timer_generators_) {
    RETURN_IF_FAILED(gen->generate_struct(comp_os));
    reactor_os << "    ";
    RETURN_IF_FAILED(gen->generate_instantiation(reactor_os));
    num_triggers++;
  }
  for (auto& gen : action_generators_) {
    RETURN_IF_FAILED(gen->generate_struct(comp_os));
    reactor_os << "    ";
    RETURN_IF_FAILED(gen->generate_instantiation(reactor_os));
    num_triggers++;
  }
  for (auto& gen : input_generators_) {
    RETURN_IF_FAILED(gen->generate_struct(comp_os));
    reactor_os << "    ";
    RETURN_IF_FAILED(gen->generate_instantiation(reactor_os));
    num_triggers += gen->port_width_;
  }
  for (auto& gen : output_generators_) {
    RETURN_IF_FAILED(gen->generate_struct(comp_os));
    reactor_os << "    ";
    RETURN_IF_FAILED(gen->generate_instantiation(reactor_os));
    num_triggers += gen->port_width_;
  }
  for (auto& gen : reaction_generators_) {
    RETURN_IF_FAILED(gen->generate_struct(comp_os));
    reactor_os << "    ";
    RETURN_IF_FAILED(gen->generate_instantiation(reactor_os));
    num_reactions++;
  }
  for (auto& gen : state_generators_) {
    reactor_os << "    ";
    RETURN_IF_FAILED(gen->generate_instantiation(reactor_os));
  }
  for (auto& gen : parameter_generators_) {
    reactor_os << "    ";
    RETURN_IF_FAILED(gen->generate_instantiation(reactor_os));
  }

  // Expanded members share a statement ID but need separate connection arrays.
  std::set<std::tuple<std::string, std::string, int>> connection_groups;
  for (auto& gen : connect_generators_) {
    if (connection_groups.emplace(gen->source_instance_name_, gen->source_port_name_, gen->unique_id).second) {
      RETURN_IF_FAILED(gen->generate_struct(comp_os));
      reactor_os << "    ";
      RETURN_IF_FAILED(gen->generate_instantiation(reactor_os));
    }
  }
  reactor_os << llvm::formatv("    LF_REACTOR_BOOKKEEPING_INSTANCES({0}, {1}, {2} );\n", num_reactions, num_triggers,
                              num_children);
  reactor_os << llvm::formatv("}Reactor_{0};\n", reactor_name_);

  stream << comp_structs;
  stream << "\n";
  stream << reactor_struct;

  return mlir::success();
}

auto CodeGenReactor::generate_constructor_signature(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  auto in_ports = reactor_op_.getInputPorts();
  auto out_ports = reactor_op_.getOutputPorts();
  auto parameterNames = reactor_op_.getParameterNames();
  auto parameterTypes = reactor_op_.getParametertypes();

  if (parameterNames.empty() && out_ports.empty() && in_ports.empty()) {
    stream << llvm::formatv("LF_REACTOR_CTOR_SIGNATURE(Reactor_{0})", reactor_name_) << " {\n";
  } else {
    stream << llvm::formatv("LF_REACTOR_CTOR_SIGNATURE_WITH_PARAMETERS(Reactor_{0}", reactor_name_);
    for (auto [nameAttr, typeAttr] : llvm::zip_equal(parameterNames, parameterTypes)) {
      auto name = mlir::cast<mlir::StringAttr>(nameAttr).getValue();
      auto type = mlir::cast<mlir::TypeAttr>(typeAttr).getValue();
      stream << llvm::formatv(", {0} {1}", to_c_type(type), name);
    }
    for (auto& out : out_ports)
      stream << llvm::formatv(", OutputExternalCtorArgs *_{0}_external", out.name.str());
    for (auto& in : in_ports)
      stream << llvm::formatv(", InputExternalCtorArgs *_{0}_external", in.name.str());
    stream << ") {\n";
  }

  return mlir::success();
}

auto CodeGenReactor::generate_constructor(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  std::string comp_ctors, reactor_ctor;
  comp_ctors.reserve(400);
  reactor_ctor.reserve(400);
  llvm::raw_string_ostream comp_os(comp_ctors), reactor_os(reactor_ctor);

  RETURN_IF_FAILED(generate_constructor_signature(reactor_os));
  reactor_os << "    LF_REACTOR_CTOR_PREAMBLE();\n";
  reactor_os << llvm::formatv("    LF_REACTOR_CTOR(Reactor_{});\n", reactor_name_);

  for (auto& gen : instance_generators_) {
    RETURN_IF_FAILED(gen->generate_constructor(comp_os));
    reactor_os << "    ";
    RETURN_IF_FAILED(gen->generate_initialization(reactor_os));
  }
  for (auto& gen : startup_generators_) {
    RETURN_IF_FAILED(gen->generate_constructor(comp_os));
    reactor_os << "    ";
    RETURN_IF_FAILED(gen->generate_initialization(reactor_os));
  }
  for (auto& gen : shutdown_generators_) {
    RETURN_IF_FAILED(gen->generate_constructor(comp_os));
    reactor_os << "    ";
    RETURN_IF_FAILED(gen->generate_initialization(reactor_os));
  }
  for (auto& gen : timer_generators_) {
    RETURN_IF_FAILED(gen->generate_constructor(comp_os));
    reactor_os << "    ";
    RETURN_IF_FAILED(gen->generate_initialization(reactor_os));
  }
  for (auto& gen : action_generators_) {
    RETURN_IF_FAILED(gen->generate_constructor(comp_os));
    reactor_os << "    ";
    RETURN_IF_FAILED(gen->generate_initialization(reactor_os));
  }
  for (auto& gen : input_generators_) {
    RETURN_IF_FAILED(gen->generate_constructor(comp_os));
    reactor_os << "    ";
    RETURN_IF_FAILED(gen->generate_initialization(reactor_os));
  }
  for (auto& gen : output_generators_) {
    RETURN_IF_FAILED(gen->generate_constructor(comp_os));
    reactor_os << "    ";
    RETURN_IF_FAILED(gen->generate_initialization(reactor_os));
  }
  for (auto& gen : reaction_generators_) {
    RETURN_IF_FAILED(gen->generate_constructor(comp_os));
    reactor_os << "    ";
    RETURN_IF_FAILED(gen->generate_initialization(reactor_os));
  }
  for (auto& gen : state_generators_) {
    reactor_os << "    ";
    RETURN_IF_FAILED(gen->generate_initialization(reactor_os));
  }
  for (auto& gen : parameter_generators_) {
    reactor_os << "    ";
    RETURN_IF_FAILED(gen->generate_initialization(reactor_os));
  }
  std::set<std::tuple<std::string, std::string, int>> connection_groups;
  for (auto& gen : connect_generators_) {
    if (connection_groups.emplace(gen->source_instance_name_, gen->source_port_name_, gen->unique_id).second) {
      RETURN_IF_FAILED(gen->generate_constructor(comp_os));
      reactor_os << "    ";
      RETURN_IF_FAILED(gen->generate_initialization(reactor_os));
    }
  }

  // Dependencies phase: register trigger/effect/observer relationships.
  for (auto& gen : reaction_generators_)
    RETURN_IF_FAILED(gen->generate_dependencies(reactor_os));
  for (auto& gen : connect_generators_)
    RETURN_IF_FAILED(gen->generate_connect_channel(reactor_os));

  reactor_os << "}\n";

  stream << comp_ctors;
  stream << "\n";
  stream << reactor_ctor;

  return mlir::success();
}

auto CodeGenReactor::generate_instantiation(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  (void)stream;
  return mlir::success();
}

auto CodeGenReactor::generate_initialization(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  (void)stream;
  return mlir::success();
}

auto CodeGenReactor::generate_constructor_declaration(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  auto in_ports = reactor_op_.getInputPorts();
  auto out_ports = reactor_op_.getOutputPorts();
  auto parameterNames = reactor_op_.getParameterNames();
  auto parameterTypes = reactor_op_.getParametertypes();

  if (parameterNames.empty() && out_ports.empty() && in_ports.empty()) {
    stream << llvm::formatv("LF_REACTOR_CTOR_SIGNATURE(Reactor_{0});\n", reactor_name_);
  } else {
    stream << llvm::formatv("LF_REACTOR_CTOR_SIGNATURE_WITH_PARAMETERS(Reactor_{0}", reactor_name_);
    for (auto [nameAttr, typeAttr] : llvm::zip_equal(parameterNames, parameterTypes)) {
      auto name = mlir::cast<mlir::StringAttr>(nameAttr).getValue();
      auto type = mlir::cast<mlir::TypeAttr>(typeAttr).getValue();
      stream << llvm::formatv(", {0} {1}", to_c_type(type), name);
    }
    for (auto& out : out_ports)
      stream << llvm::formatv(", OutputExternalCtorArgs *_{0}_external", out.name.str());
    for (auto& in : in_ports)
      stream << llvm::formatv(", InputExternalCtorArgs *_{0}_external", in.name.str());
    stream << ");\n";
  }
  return mlir::success();
}

auto CodeGenReactor::generate_header_file() -> mlir::LogicalResult {
  auto base_path = base_path_;
  auto header_file_path = base_path.append(llvm::formatv("{0}.h", reactor_name_).str());
  rflow_context_->register_header_file(header_file_path);
  LLVM_DEBUG(llvm::dbgs() << "Generating: " << header_file_path.string() << "\n");

  std::error_code ec;
  llvm::raw_fd_ostream header_file(header_file_path.string(), ec, llvm::sys::fs::OF_Text);

  if (ec) {
    reactor_op_.emitError("cannot create output file '") << header_file_path.string() << "': " << ec.message();
    return mlir::failure();
  }

  std::string capitalized_name = reactor_name_;
  std::ranges::transform(capitalized_name, capitalized_name.begin(), ::toupper);

  header_file << llvm::formatv("#ifndef LFC_GEN_{0}_H", capitalized_name) << "\n"
              << llvm::formatv("#define LFC_GEN_{0}_H", capitalized_name) << "\n\n\n"
              << "#include \"reactor-uc/reactor-uc.h\"\n";

  for (auto& gen : instance_generators_)
    RETURN_IF_FAILED(gen->generate_include(header_file));
  header_file << "\n\n";

  RETURN_IF_FAILED(this->generate_struct(header_file));
  header_file << "\n";
  RETURN_IF_FAILED(this->generate_constructor_declaration(header_file));

  header_file << llvm::formatv("#endif // LFC_GEN_{0}_H", capitalized_name);

  return mlir::success();
}

auto CodeGenReactor::generate_c_file() -> mlir::LogicalResult {
  auto base_path = base_path_;
  auto c_file_path = base_path.append(llvm::formatv("{0}.c", reactor_name_).str());
  rflow_context_->register_source_file(c_file_path);

  LLVM_DEBUG(llvm::dbgs() << "Generating: " << c_file_path.string() << "\n");

  std::error_code ec;
  llvm::raw_fd_ostream c_file(c_file_path.string(), ec, llvm::sys::fs::OF_Text);

  if (ec) {
    reactor_op_.emitError("cannot create output file '") << c_file_path.string() << "': " << ec.message();
    return mlir::failure();
  }

  c_file << llvm::formatv("#include \"{0}.h\"\n\n", reactor_name_);

  RETURN_IF_FAILED(this->generate_constructor(c_file));
  c_file << "\n";

  RETURN_IF_FAILED(this->generate_initialization(c_file));

  return mlir::success();
}

auto CodeGenReactor::generate_children() -> mlir::LogicalResult {
  for (auto& gen : instance_generators_)
    RETURN_IF_FAILED(gen->generate_child());

  return mlir::success();
}
