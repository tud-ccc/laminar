//
// Created by tanneberger on 5/4/26.
//

#include "rflow-mlir/Target/ReactorUC/elements/reactor.hpp"

#include "rflow-mlir/Target/ReactorUC/elements/action.hpp"
#include "rflow-mlir/Target/ReactorUC/elements/timer.hpp"
#include "rflow-mlir/Target/ReactorUC/elements/connect.hpp"
#include "rflow-mlir/Target/ReactorUC/elements/input.hpp"
#include "rflow-mlir/Target/ReactorUC/elements/instance.hpp"
#include "rflow-mlir/Target/ReactorUC/elements/output.hpp"
#include "rflow-mlir/Target/ReactorUC/elements/parameter.hpp"
#include "rflow-mlir/Target/ReactorUC/elements/reaction.hpp"
#include "rflow-mlir/Target/ReactorUC/elements/startup.hpp"
#include "rflow-mlir/Target/ReactorUC/elements/state.hpp"

#include "mlir/IR/SymbolTable.h"
#include "llvm/ADT/TypeSwitch.h"
#include "llvm/Support/Debug.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/FormatVariadic.h"
#include "llvm/Support/raw_ostream.h"

#define DEBUG_TYPE "rflow-codegen"

auto CodeGenReactor::analyze() -> mlir::LogicalResult {
  // Ports are block arguments, not ops — collect them directly from the reactor.
  auto inPorts = reactor_op_.getInputPorts();
  inputs_ = std::vector<mlir::rflow::ReactorOp::PortInfo>(inPorts.begin(), inPorts.end());
  auto outPorts = reactor_op_.getOutputPorts();
  outputs_ = std::vector<mlir::rflow::ReactorOp::PortInfo>(outPorts.begin(), outPorts.end());

  for (auto& operation : reactor_op_.getOps()) {
    llvm::TypeSwitch<mlir::Operation*>(&operation)
        .Case<mlir::rflow::ActionOp>([&](mlir::rflow::ActionOp action_op) { actions_.push_back(action_op); })
        .Case<mlir::rflow::TimerOp>([&](mlir::rflow::TimerOp timer_op) { timers_.push_back(timer_op); })
        .Case<mlir::rflow::ReactionOp>([&](mlir::rflow::ReactionOp reaction_op) { reactions_.push_back(reaction_op); })
        .Case<mlir::rflow::StateOp>([&](mlir::rflow::StateOp state_op) { states_.push_back(state_op); })
        .Case<mlir::rflow::StartupOp>([&](mlir::rflow::StartupOp startup_op) { startups_.push_back(startup_op); })
        .Case<mlir::rflow::InstanceOp>([&](mlir::rflow::InstanceOp instance_op) { instances_.push_back(instance_op); })
        .Case<mlir::rflow::ConnectOp>([&](mlir::rflow::ConnectOp connect_op) { connect_ops_.push_back(connect_op); })
        .Case<mlir::rflow::ParameterOp>(
            [&](mlir::rflow::ParameterOp parameter_op) { parameter_ops_.push_back(parameter_op); })
        .Default([&](mlir::Operation* op) {
          op->emitWarning("unhandled op in reactor body: '") << op->getName().getStringRef() << "'";
        });
  }
  if (instance_op_.getParameters().has_value()) {
    for (auto parameter : instance_op_.getParametersAttr()) {
      parameter_definitions_[parameter.getName().str()] = parameter.getValue();
    }
  }

  return mlir::success();
}

auto CodeGenReactor::generate_struct(llvm::raw_ostream& stream) -> mlir::LogicalResult {

  std::string component_structs, reactor_struct;
  reactor_struct.reserve(400);
  component_structs.reserve(400);
  llvm::raw_string_ostream components_structs_os(component_structs);
  llvm::raw_string_ostream reactor_struct_os(reactor_struct);
  std::size_t num_reactions = 0, num_triggers = 0, num_children = 0;

  reactor_struct_os << "typedef struct {\n";
  reactor_struct_os << "    Reactor super;\n";

  for (auto instance : instances_) {
    auto instance_code_gen = CodeGenInstance(instance, rflow_context_, base_path_);
    RETURN_IF_FAILED(instance_code_gen.generate_struct(components_structs_os));

    reactor_struct_os << "    ";
    RETURN_IF_FAILED(instance_code_gen.generate_instantiation(reactor_struct_os));

    // Emit port bookkeeping macros required by LF_DEFINE_CHILD_OUTPUT_ARGS / LF_DEFINE_CHILD_INPUT_ARGS
    {
      mlir::SymbolTable symbol_table(rflow_context_->get_module_op());
      auto* resolved = symbol_table.lookup(instance.getReactorTypeAttr().getValue());
      if (auto child_op = llvm::dyn_cast_or_null<mlir::rflow::ReactorOp>(resolved)) {
        auto inst_name = instance.getSymName().str();
        auto& parent_block = reactor_op_.getBody().front();
        auto out_ports = child_op.getOutputPorts();
        for (unsigned i = 0; i < out_ports.size(); ++i) {
          auto pname = out_ports[i].name.str();
          unsigned nc = mlir::rflow::analysis::countInstanceOutputConnections(inst_name, i, parent_block);
          reactor_struct_os << llvm::formatv("    LF_CHILD_OUTPUT_CONNECTIONS({0}, {1}, 1, 1, {2});\n", inst_name,
                                             pname, nc);
          reactor_struct_os << llvm::formatv("    LF_CHILD_OUTPUT_EFFECTS({0}, {1}, 1, 1, 0);\n", inst_name, pname);
          reactor_struct_os << llvm::formatv("    LF_CHILD_OUTPUT_OBSERVERS({0}, {1}, 1, 1, 0);\n", inst_name, pname);
        }
        for (auto& in_port : child_op.getInputPorts()) {
          reactor_struct_os << llvm::formatv("    LF_CHILD_INPUT_SOURCES({0}, {1}, 1, 1, 0);\n", inst_name,
                                             in_port.name.str());
        }
      }
    }

    num_children++;
  }

  for (auto startup : startups_) {
    auto startup_code_gen = CodeGenStartup(startup, rflow_context_);
    RETURN_IF_FAILED(startup_code_gen.generate_struct(components_structs_os));

    reactor_struct_os << "    ";
    RETURN_IF_FAILED(startup_code_gen.generate_instantiation(reactor_struct_os));

    num_triggers++;
  }

  for (auto timer_op : timers_) {
    auto timer_code_gen = CodeGenTimer(timer_op, rflow_context_);
    RETURN_IF_FAILED(timer_code_gen.generate_struct(components_structs_os));

    reactor_struct_os << "    ";
    RETURN_IF_FAILED(timer_code_gen.generate_instantiation(reactor_struct_os));

    num_triggers++;
  }

  for (auto action_op : actions_) {
    auto action_code_gen = CodeGenAction(action_op, rflow_context_);
    RETURN_IF_FAILED(action_code_gen.generate_struct(components_structs_os));

    reactor_struct_os << "    ";
    RETURN_IF_FAILED(action_code_gen.generate_instantiation(reactor_struct_os));

    num_triggers++;
  }

  for (auto input_op : inputs_) {
    auto input_code_gen = CodeGenInput(input_op, reactor_op_, rflow_context_);
    RETURN_IF_FAILED(input_code_gen.generate_struct(components_structs_os));

    reactor_struct_os << "    ";
    RETURN_IF_FAILED(input_code_gen.generate_instantiation(reactor_struct_os));

    num_triggers++;
  }

  for (auto output_op : outputs_) {
    auto output_code_gen = CodeGenOutput(output_op, reactor_op_, rflow_context_);
    RETURN_IF_FAILED(output_code_gen.generate_struct(components_structs_os));

    reactor_struct_os << "    ";
    RETURN_IF_FAILED(output_code_gen.generate_instantiation(reactor_struct_os));

    num_triggers++;
  }

  for (auto reaction_op : reactions_) {
    auto reaction_code_gen = CodeGenReaction(reaction_op, rflow_context_);
    RETURN_IF_FAILED(reaction_code_gen.generate_struct(components_structs_os));

    reactor_struct_os << "    ";
    RETURN_IF_FAILED(reaction_code_gen.generate_instantiation(reactor_struct_os));

    num_reactions++;
  }

  for (auto state_op : states_) {
    auto state_code_gen = CodeGenState(state_op, rflow_context_);

    reactor_struct_os << "    ";
    RETURN_IF_FAILED(state_code_gen.generate_instantiation(reactor_struct_os));
  }

  for (auto parameter_op : parameter_ops_) {
    auto name = parameter_op.getSymName().str();
    if (!parameter_definitions_.contains(name)) {
      parameter_op.emitError("unknown parameter '") << name << "' has no definition at instantiation site";
      return mlir::failure();
    }
    auto value = parameter_definitions_.at(name);
    auto parameter_code_gen = CodeGenParameter(parameter_op, rflow_context_, value);
    reactor_struct_os << "    ";
    RETURN_IF_FAILED(parameter_code_gen.generate_instantiation(reactor_struct_os));
  }

  for (auto connection_op : connect_ops_) {
    auto connection_code_gen = CodeGenConnect(connection_op, rflow_context_);
    RETURN_IF_FAILED(connection_code_gen.generate_struct(components_structs_os));

    reactor_struct_os << "    ";
    RETURN_IF_FAILED(connection_code_gen.generate_instantiation(reactor_struct_os));
  }

  reactor_struct_os << llvm::formatv("LF_REACTOR_BOOKKEEPING_INSTANCES({0}, {1}, {2});\n", num_reactions, num_triggers,
                                     num_children);
  reactor_struct_os << "}" << llvm::formatv(" Reactor_{0};\n", reactor_name_);

  stream << component_structs;
  stream << "\n";
  stream << reactor_struct;

  return mlir::success();
}

auto CodeGenReactor::generate_constructor_signature(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  if (outputs_.empty() && inputs_.empty()) {
    stream << llvm::formatv("LF_REACTOR_CTOR_SIGNATURE(Reactor_{0})", reactor_name_) << " {\n";
  } else {
    stream << llvm::formatv("LF_REACTOR_CTOR_SIGNATURE_WITH_PARAMETERS(Reactor_{0}", reactor_name_);
    for (auto& out : outputs_)
      stream << llvm::formatv(", OutputExternalCtorArgs *_{0}_external", out.name.str());
    for (auto& in : inputs_)
      stream << llvm::formatv(", InputExternalCtorArgs *_{0}_external", in.name.str());
    stream << ") {\n";
  }

  return mlir::success();
}

auto CodeGenReactor::generate_constructor(llvm::raw_ostream& stream) -> mlir::LogicalResult {

  std::string component_constructors, reactor_constructor;
  component_constructors.reserve(400);
  reactor_constructor.reserve(400);
  llvm::raw_string_ostream component_constructors_os(component_constructors);
  llvm::raw_string_ostream reactor_constructor_os(reactor_constructor);

  RETURN_IF_FAILED(generate_constructor_signature(reactor_constructor_os));
  reactor_constructor_os << "    LF_REACTOR_CTOR_PREAMBLE();\n";
  reactor_constructor_os << llvm::formatv("    LF_REACTOR_CTOR(Reactor_{});\n", reactor_name_);

  for (auto instance : instances_) {
    auto instance_code_gen = CodeGenInstance(instance, rflow_context_, base_path_);
    RETURN_IF_FAILED(instance_code_gen.generate_constructor(component_constructors_os));

    reactor_constructor_os << "    ";
    RETURN_IF_FAILED(instance_code_gen.generate_initialization(reactor_constructor_os));
  }

  for (auto startup : startups_) {
    auto startup_code_gen = CodeGenStartup(startup, rflow_context_);
    RETURN_IF_FAILED(startup_code_gen.generate_constructor(component_constructors_os));

    reactor_constructor_os << "    ";
    RETURN_IF_FAILED(startup_code_gen.generate_initialization(reactor_constructor_os));
  }

  for (auto timer_op : timers_) {
    auto timer_code_gen = CodeGenTimer(timer_op, rflow_context_);
    RETURN_IF_FAILED(timer_code_gen.generate_constructor(component_constructors_os));

    reactor_constructor_os << "    ";
    RETURN_IF_FAILED(timer_code_gen.generate_initialization(reactor_constructor_os));
  }

  for (auto action_op : actions_) {
    auto action_code_gen = CodeGenAction(action_op, rflow_context_);
    RETURN_IF_FAILED(action_code_gen.generate_constructor(component_constructors_os));

    reactor_constructor_os << "    ";
    RETURN_IF_FAILED(action_code_gen.generate_initialization(reactor_constructor_os));
  }

  for (auto input_op : inputs_) {
    auto input_code_gen = CodeGenInput(input_op, reactor_op_, rflow_context_);
    RETURN_IF_FAILED(input_code_gen.generate_constructor(component_constructors_os));

    reactor_constructor_os << "    ";
    RETURN_IF_FAILED(input_code_gen.generate_initialization(reactor_constructor_os));
  }

  for (auto output_op : outputs_) {
    auto output_code_gen = CodeGenOutput(output_op, reactor_op_, rflow_context_);
    RETURN_IF_FAILED(output_code_gen.generate_constructor(component_constructors_os));

    reactor_constructor_os << "    ";
    RETURN_IF_FAILED(output_code_gen.generate_initialization(reactor_constructor_os));
  }

  for (auto reaction_op : reactions_) {
    auto reaction_code_gen = CodeGenReaction(reaction_op, rflow_context_);
    RETURN_IF_FAILED(reaction_code_gen.generate_constructor(component_constructors_os));

    reactor_constructor_os << "    ";
    RETURN_IF_FAILED(reaction_code_gen.generate_initialization(reactor_constructor_os));
  }

  for (auto state_op : states_) {
    auto state_code_gen = CodeGenState(state_op, rflow_context_);
    reactor_constructor_os << "    ";
    RETURN_IF_FAILED(state_code_gen.generate_initialization(reactor_constructor_os));
  }

  for (auto parameter_op : parameter_ops_) {
    auto name = parameter_op.getSymName().str();
    if (!parameter_definitions_.contains(name)) {
      parameter_op.emitError("unknown parameter '") << name << "' has no definition at instantiation site";
      return mlir::failure();
    }
    auto value = parameter_definitions_.at(name);
    auto parameter_code_gen = CodeGenParameter(parameter_op, rflow_context_, value);
    reactor_constructor_os << "    ";
    RETURN_IF_FAILED(parameter_code_gen.generate_initialization(reactor_constructor_os));
  }

  for (auto connection_op : connect_ops_) {
    auto connection_code_gen = CodeGenConnect(connection_op, rflow_context_);
    RETURN_IF_FAILED(connection_code_gen.generate_constructor(component_constructors_os));

    reactor_constructor_os << "    ";
    RETURN_IF_FAILED(connection_code_gen.generate_initialization(reactor_constructor_os));
  }

  for (auto reaction_op : reactions_) {
    auto reaction_code_gen = CodeGenReaction(reaction_op, rflow_context_);
    RETURN_IF_FAILED(reaction_code_gen.generate_dependencies(reactor_constructor_os));
  }

  reactor_constructor_os << "}\n";

  stream << component_constructors;
  stream << "\n";
  stream << reactor_constructor;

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
  if (outputs_.empty() && inputs_.empty()) {
    stream << llvm::formatv("LF_REACTOR_CTOR_SIGNATURE(Reactor_{0});\n", reactor_name_);
  } else {
    stream << llvm::formatv("LF_REACTOR_CTOR_SIGNATURE_WITH_PARAMETERS(Reactor_{0}", reactor_name_);
    for (auto& out : outputs_)
      stream << llvm::formatv(", OutputExternalCtorArgs *_{0}_external", out.name.str());
    for (auto& in : inputs_)
      stream << llvm::formatv(", InputExternalCtorArgs *_{0}_external", in.name.str());
    stream << ");\n";
  }
  return mlir::success();
}

auto CodeGenReactor::generate_header_file() -> mlir::LogicalResult {
  auto base_path = base_path_;
  auto header_file_path = base_path.append(llvm::formatv("{0}.h", instance_op_.getSymName()).str());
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
              << llvm::formatv("#define LFC_GEN_{0}_H", capitalized_name) << "\n"
              << "#include \"reactor-uc/reactor-uc.h\"\n";
  //<< "#include \"_lf_preamble.h\"\n";

  for (auto instance_op : instances_) {
    auto code_gen_instance = CodeGenInstance(instance_op, rflow_context_, base_path_);
    RETURN_IF_FAILED(code_gen_instance.generate_include(header_file));
  }

  RETURN_IF_FAILED(this->generate_struct(header_file));
  header_file << "\n";
  RETURN_IF_FAILED(this->generate_constructor_declaration(header_file));

  header_file << llvm::formatv("#endif // LFC_GEN_{0}_H", capitalized_name);

  return mlir::success();
}

auto CodeGenReactor::generate_c_file() -> mlir::LogicalResult {
  auto base_path = base_path_;
  auto c_file_path = base_path.append(llvm::formatv("{0}.c", instance_op_.getSymName()).str());
  rflow_context_->register_source_file(c_file_path);

  LLVM_DEBUG(llvm::dbgs() << "Generating: " << c_file_path.string() << "\n");

  std::error_code ec;
  llvm::raw_fd_ostream c_file(c_file_path.string(), ec, llvm::sys::fs::OF_Text);

  if (ec) {
    reactor_op_.emitError("cannot create output file '") << c_file_path.string() << "': " << ec.message();
    return mlir::failure();
  }

  c_file << llvm::formatv("#include \"./{0}.h\"\n", instance_op_.getSymName());

  RETURN_IF_FAILED(this->generate_constructor(c_file));
  c_file << "\n";

  RETURN_IF_FAILED(this->generate_initialization(c_file));

  return mlir::success();
}

auto CodeGenReactor::generate_children() -> mlir::LogicalResult {
  for (auto instance_op : instances_) {
    auto codegen_instance = CodeGenInstance(instance_op, rflow_context_, base_path_);
    RETURN_IF_FAILED(codegen_instance.generate_child());
  }

  return mlir::success();
}
