//
// Created by tanneberger on 5/4/26.
//

#include "rflow-mlir/Target/ReactorUC/elements/reactor.hpp"

#include "rflow-mlir/Target/ReactorUC/elements/action.hpp"
#include "rflow-mlir/Target/ReactorUC/elements/connect.hpp"
#include "rflow-mlir/Target/ReactorUC/elements/input.hpp"
#include "rflow-mlir/Target/ReactorUC/elements/instance.hpp"
#include "rflow-mlir/Target/ReactorUC/elements/output.hpp"
#include "rflow-mlir/Target/ReactorUC/elements/parameter.hpp"
#include "rflow-mlir/Target/ReactorUC/elements/reaction.hpp"
#include "rflow-mlir/Target/ReactorUC/elements/startup.hpp"
#include "rflow-mlir/Target/ReactorUC/elements/state.hpp"

#include "llvm/ADT/TypeSwitch.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/FormatVariadic.h"
#include "llvm/Support/raw_ostream.h"

#include <ios>
#include <iostream>
#include <llvm/IR/Type.h>

auto CodeGenReactor::analyze() -> code_gen_status {
  for (auto& operation : reactor_op_.getOps()) {
    llvm::TypeSwitch<mlir::Operation*>(&operation)
        .Case<mlir::rflow::ActionOp>([&](mlir::rflow::ActionOp action_op) { actions_.push_back(action_op); })
        .Case<mlir::rflow::ReactionOp>([&](mlir::rflow::ReactionOp reaction_op) { reactions_.push_back(reaction_op); })
        .Case<mlir::rflow::StateOp>([&](mlir::rflow::StateOp state_op) { states_.push_back(state_op); })
        .Case<mlir::rflow::StartupOp>([&](mlir::rflow::StartupOp startup_op) { startups_.push_back(startup_op); })
        .Case<mlir::rflow::InstanceOp>([&](mlir::rflow::InstanceOp instance_op) { instances_.push_back(instance_op); })
        .Case<mlir::rflow::ConnectOp>([&](mlir::rflow::ConnectOp connect_op) { connect_ops_.push_back(connect_op); })
        .Case<mlir::rflow::ParameterOp>(
            [&](mlir::rflow::ParameterOp parameter_op) { parameter_ops_.push_back(parameter_op); })
        .Default([&](mlir::Operation* op) {
          std::cerr << "Unhandled OP: " << op->getName().getStringRef().str() << std::endl;
        });
  }
  if (instance_op_.getParameters().has_value()) {
    for (auto parameter : instance_op_.getParametersAttr()) {
      parameter_definitions_[parameter.getName().str()] = parameter.getValue();
    }
  }

  return SUCCESS;
}

auto CodeGenReactor::generate_struct(llvm::raw_ostream& stream) -> code_gen_status {

  std::string component_structs, reactor_struct;
  reactor_struct.reserve(400);
  component_structs.reserve(400);
  llvm::raw_string_ostream components_structs_os(component_structs);
  llvm::raw_string_ostream reactor_struct_os(reactor_struct);
  code_gen_status status;
  std::size_t num_reactions = 0, num_triggers = 0, num_children = 0;

  reactor_struct_os << "typedef struct {\n";

  for (auto instance : instances_) {
    auto instance_code_gen = CodeGenInstance(instance, rflow_context_, base_path_);
    status = instance_code_gen.generate_struct(components_structs_os);
    assert(status == SUCCESS);

    reactor_struct_os << "    ";
    status = instance_code_gen.generate_initialization(reactor_struct_os);
    assert(status == SUCCESS);

    num_children++;
  }

  for (auto startup : startups_) {
    auto startup_code_gen = CodeGenStartup(startup, rflow_context_);
    status = startup_code_gen.generate_struct(components_structs_os);
    assert(status == SUCCESS);

    reactor_struct_os << "    ";
    status = startup_code_gen.generate_instantiation(reactor_struct_os);
    assert(status == SUCCESS);

    num_triggers++;
  }

  for (auto action_op : actions_) {
    auto action_code_gen = CodeGenAction(action_op, rflow_context_);
    status = action_code_gen.generate_struct(components_structs_os);
    assert(status == SUCCESS);

    reactor_struct_os << "    ";
    status = action_code_gen.generate_instantiation(reactor_struct_os);
    assert(status == SUCCESS);

    num_triggers++;
  }

  for (auto input_op : inputs_) {
    auto input_code_gen = CodeGenInput(input_op, reactor_op_, rflow_context_);
    status = input_code_gen.generate_struct(components_structs_os);
    assert(status == SUCCESS);

    reactor_struct_os << "    ";
    status = input_code_gen.generate_instantiation(reactor_struct_os);
    assert(status == SUCCESS);

    num_triggers++;
  }

  for (auto output_op : outputs_) {
    auto output_code_gen = CodeGenOutput(output_op, reactor_op_, rflow_context_);
    status = output_code_gen.generate_struct(components_structs_os);
    assert(status == SUCCESS);

    reactor_struct_os << "    ";
    status = output_code_gen.generate_instantiation(reactor_struct_os);
    assert(status == SUCCESS);

    num_triggers++;
  }

  for (auto reaction_op : reactions_) {
    auto reaction_code_gen = CodeGenReaction(reaction_op, rflow_context_);
    status = reaction_code_gen.generate_struct(components_structs_os);
    assert(status == SUCCESS);

    reactor_struct_os << "    ";
    status = reaction_code_gen.generate_instantiation(reactor_struct_os);
    assert(status == SUCCESS);

    num_reactions++;
  }

  for (auto state_op : states_) {
    auto state_code_gen = CodeGenState(state_op, rflow_context_);

    reactor_struct_os << "    ";
    status = state_code_gen.generate_instantiation(reactor_struct_os);
    assert(status == SUCCESS);
  }

  for (auto parameter_op : parameter_ops_) {
    auto name = parameter_op.getSymName().str();
    if (!parameter_definitions_.contains(name)) {
      std::cerr << "Unknown parameter name: " << name << std::endl;
      std::exit(1);
    }
    auto value = parameter_definitions_.at(name);
    auto parameter_code_gen = CodeGenParameter(parameter_op, rflow_context_, value);
    reactor_struct_os << "    ";
    status = parameter_code_gen.generate_instantiation(reactor_struct_os);
    assert(status == SUCCESS);
  }

  for (auto connection_op : connect_ops_) {
    auto connection_code_gen = CodeGenConnect(connection_op, rflow_context_);
    status = connection_code_gen.generate_struct(components_structs_os);
    assert(status == SUCCESS);

    reactor_struct_os << "    ";
    status = connection_code_gen.generate_instantiation(reactor_struct_os);
    assert(status == SUCCESS);
  }

  reactor_struct_os << llvm::formatv("LF_REACTOR_BOOKKEEPING_INSTANCES({0}, {1}, {2});\n", num_reactions, num_triggers,
                                     num_children);
  reactor_struct_os << "}" << llvm::formatv(" Reactor_{0} \n", reactor_name_);

  stream << component_structs;
  stream << "\n";
  stream << reactor_struct;

  return SUCCESS;
}

auto CodeGenReactor::generate_constructor(llvm::raw_ostream& stream) -> code_gen_status {

  std::string component_constructors, reactor_constructor;
  component_constructors.reserve(400);
  reactor_constructor.reserve(400);
  llvm::raw_string_ostream component_constructors_os(component_constructors);
  llvm::raw_string_ostream reactor_constructor_os(reactor_constructor);
  code_gen_status status;

  reactor_constructor_os << llvm::formatv("LF_REACTOR_CTOR_SIGNATURE_WITH_PARAMETERS(Reactor_{0} , "
                                          "OutputExternalCtorArgs *_out_external)",
                                          reactor_name_)
                         << " {\n";
  reactor_constructor_os << "    LF_REACTOR_CTOR_PREAMBLE();\n";

  for (auto instance : instances_) {
    auto instance_code_gen = CodeGenInstance(instance, rflow_context_, base_path_);
    status = instance_code_gen.generate_constructor(component_constructors_os);
    assert(status == SUCCESS);

    reactor_constructor_os << "    ";
    status = instance_code_gen.generate_initialization(reactor_constructor_os);
    assert(status == SUCCESS);
  }

  for (auto startup : startups_) {
    auto startup_code_gen = CodeGenStartup(startup, rflow_context_);
    status = startup_code_gen.generate_constructor(component_constructors_os);
    assert(status == SUCCESS);

    reactor_constructor_os << "    ";
    status = startup_code_gen.generate_initialization(reactor_constructor_os);
    assert(status == SUCCESS);
  }

  for (auto action_op : actions_) {
    auto action_code_gen = CodeGenAction(action_op, rflow_context_);
    status = action_code_gen.generate_constructor(component_constructors_os);
    assert(status == SUCCESS);

    reactor_constructor_os << "    ";
    status = action_code_gen.generate_initialization(reactor_constructor_os);
    assert(status == SUCCESS);
  }

  for (auto input_op : inputs_) {
    auto input_code_gen = CodeGenInput(input_op, reactor_op_, rflow_context_);
    status = input_code_gen.generate_constructor(component_constructors_os);
    assert(status == SUCCESS);

    reactor_constructor_os << "    ";
    status = input_code_gen.generate_initialization(reactor_constructor_os);
    assert(status == SUCCESS);
  }

  for (auto output_op : outputs_) {
    auto output_code_gen = CodeGenOutput(output_op, reactor_op_, rflow_context_);
    status = output_code_gen.generate_constructor(component_constructors_os);
    assert(status == SUCCESS);

    reactor_constructor_os << "    ";
    status = output_code_gen.generate_initialization(reactor_constructor_os);
    assert(status == SUCCESS);
  }

  for (auto reaction_op : reactions_) {
    auto reaction_code_gen = CodeGenReaction(reaction_op, rflow_context_);
    status = reaction_code_gen.generate_constructor(component_constructors_os);
    assert(status == SUCCESS);

    reactor_constructor_os << "    ";
    status = reaction_code_gen.generate_instantiation(reactor_constructor_os);
    assert(status == SUCCESS);
  }

  for (auto state_op : states_) {
    auto state_code_gen = CodeGenState(state_op, rflow_context_);
    reactor_constructor_os << "    ";
    status = state_code_gen.generate_initialization(reactor_constructor_os);
    assert(status == SUCCESS);
  }

  for (auto parameter_op : parameter_ops_) {
    auto name = parameter_op.getSymName().str();
    if (!parameter_definitions_.contains(name)) {
      std::cerr << "Unknown parameter name: " << name << std::endl;
      std::exit(1);
    }
    auto value = parameter_definitions_.at(name);
    auto parameter_code_gen = CodeGenParameter(parameter_op, rflow_context_, value);
    reactor_constructor_os << "    ";
    status = parameter_code_gen.generate_initialization(reactor_constructor_os);
    assert(status == SUCCESS);
  }

  for (auto connection_op : connect_ops_) {
    auto connection_code_gen = CodeGenConnect(connection_op, rflow_context_);
    status = connection_code_gen.generate_constructor(component_constructors_os);
    assert(status == SUCCESS);

    reactor_constructor_os << "    ";
    status = connection_code_gen.generate_initialization(reactor_constructor_os);
    assert(status == SUCCESS);
  }

  for (auto reaction_op : reactions_) {
    auto reaction_code_gen = CodeGenReaction(reaction_op, rflow_context_);
    // reactor_constructor_os << "    ";
    status = reaction_code_gen.generate_dependencies(reactor_constructor_os);
    assert(status == SUCCESS);
  }

  reactor_constructor_os << "}\n";

  stream << component_constructors;
  stream << "\n";
  stream << reactor_constructor;

  return SUCCESS;
}

auto CodeGenReactor::generate_instantiation(llvm::raw_ostream& stream) -> code_gen_status {
  (void)stream;
  return SUCCESS;
}

auto CodeGenReactor::generate_initialization(llvm::raw_ostream& stream) -> code_gen_status {
  (void)stream;
  return SUCCESS;
}

auto CodeGenReactor::generate_constructor_declaration(llvm::raw_ostream& stream) -> code_gen_status {
  stream << llvm::formatv("LF_REACTOR_CTOR_SIGNATURE_WITH_PARAMETERS(Reactor_{0}, "
                          "OutputExternalCtorArgs *_out_external );\n",
                          reactor_name_);
  return SUCCESS;
}

auto CodeGenReactor::generate_header_file() -> code_gen_status {
  auto base_path = base_path_;
  auto header_file_path = base_path.append(llvm::formatv("{0}.h", instance_op_.getSymName()).str());
  rflow_context_->register_header_file(header_file_path);
  std::cout << "Generating: " << header_file_path << "\n";

  std::error_code ec;
  llvm::raw_fd_ostream header_file(header_file_path.string(), ec, llvm::sys::fs::OF_Text);

  if (ec) {
    llvm::errs() << "Could not open file: " << header_file_path << " with error: " << ec.message() << "\n";
    llvm::report_fatal_error("Cannot create and open file!");
  }

  std::string capitalized_name = reactor_name_;
  std::ranges::transform(capitalized_name, capitalized_name.begin(), ::toupper);

  header_file << llvm::formatv("#ifndef LFC_GEN_{0}_H", capitalized_name) << "\n"
              << llvm::formatv("#define LFC_GEN_{0}_H", capitalized_name) << "\n"
              << "#include \"reactor-uc/reactor-uc.h\"\n"
              << "#include \"_lf_preamble.h\"\n";

  for (auto instance_op : instances_) {
    auto code_gen_instance = CodeGenInstance(instance_op, rflow_context_, base_path_);
    code_gen_instance.generate_include(header_file);
  }

  this->generate_struct(header_file);
  header_file << "\n";
  this->generate_constructor_declaration(header_file);

  header_file << llvm::formatv("#endif // LFC_GEN_{0}_H", capitalized_name);

  return SUCCESS;
}
auto CodeGenReactor::generate_c_file() -> code_gen_status {
  auto base_path = base_path_;
  auto c_file_path = base_path.append(llvm::formatv("{0}.c", instance_op_.getSymName()).str());
  rflow_context_->register_source_file(c_file_path);

  std::cout << "Generating: " << c_file_path << "\n";

  std::error_code ec;
  llvm::raw_fd_ostream c_file(c_file_path.string(), ec, llvm::sys::fs::OF_Text);

  if (ec) {
    llvm::errs() << "Could not open file: " << c_file_path << " with error: " << ec.message() << "\n";
    llvm::report_fatal_error("Cannot create and open file!");
  }

  c_file << llvm::formatv("#include \"./{0}.h\"\n", instance_op_.getSymName());

  this->generate_constructor(c_file);
  c_file << "\n";

  this->generate_initialization(c_file);
  return SUCCESS;
}
auto CodeGenReactor::generate_children() -> code_gen_status {
  for (auto instance_op : instances_) {
    auto codegen_instance = CodeGenInstance(instance_op, rflow_context_, base_path_);
    codegen_instance.generate_child();
  }

  return SUCCESS;
}
