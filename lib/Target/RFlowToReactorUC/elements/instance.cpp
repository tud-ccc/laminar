//
// Created by tanneberger on 5/7/26.
//

#include "rflow-mlir/Target/RFlowToReactorUC/elements/instance.hpp"
#include "rflow-analysis/elements/reaction.hpp"

#include "rflow-mlir/Target/RFlowToReactorUC/elements/reactor.hpp"
#include "rflow-mlir/Target/RFlowToReactorUC/elements/preamble.hpp"

#include "mlir/Dialect/Arith/IR/Arith.h"
#include "mlir/IR/SymbolTable.h"
#include "llvm/Support/FormatVariadic.h"

static std::optional<std::string> getCArgument(mlir::Value value, mlir::rflow::InstanceOp instanceOp) {
  if (auto constant = value.getDefiningOp<mlir::arith::ConstantOp>()) {
    if (auto integer = mlir::dyn_cast<mlir::IntegerAttr>(constant.getValue()))
      return std::to_string(integer.getInt());
    if (auto floating = mlir::dyn_cast<mlir::FloatAttr>(constant.getValue()))
      return std::to_string(floating.getValueAsDouble());
  }

  if (auto blockArgument = mlir::dyn_cast<mlir::BlockArgument>(value)) {
    auto parentReactor = instanceOp->getParentOfType<mlir::rflow::ReactorOp>();
    auto parameterNames = parentReactor.getParameterNames();
    if (blockArgument.getArgNumber() < parameterNames.size()) {
      auto name = mlir::cast<mlir::StringAttr>(parameterNames[blockArgument.getArgNumber()]).getValue();
      return llvm::formatv("self->{0}", name).str();
    }
  }

  return std::nullopt;
}

CodeGenInstance::CodeGenInstance(mlir::rflow::InstanceOp instance_op,
                                 const std::shared_ptr<RFlowContext>& rflow_context,
                                 const std::filesystem::path& base_path)
    : instance_op_(instance_op)
    , rflow_context_(rflow_context)
    , base_path_(base_path) {
  instance_name_ = mlir::dyn_cast<mlir::NameLoc>(instance_op_.getLoc()).getName().str();
  reactor_type_ = instance_op_.getReactorType();
  bank_width_ = instance_op_.getWidth().value_or(1);

  mlir::SymbolTable symbol_table(rflow_context_->get_module_op());
  resolved_reactor_op_ = llvm::dyn_cast_or_null<mlir::rflow::ReactorOp>(symbol_table.lookup(reactor_type_));
}

auto CodeGenInstance::generate_struct(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  (void)stream;
  return mlir::success();
}

auto CodeGenInstance::generate_constructor(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  (void)stream;
  return mlir::success();
}

auto CodeGenInstance::generate_instantiation(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  stream << llvm::formatv("LF_CHILD_REACTOR_INSTANCE(Reactor_{0}, {1}, {2});\n\n", reactor_type_, instance_name_,
                          bank_width_);

  if (!resolved_reactor_op_)
    return mlir::success();

  auto parent_reactor = instance_op_->getParentOfType<mlir::rflow::ReactorOp>();
  auto& parent_block = parent_reactor.getBody().front();

  auto out_ports = resolved_reactor_op_.getOutputPorts();
  for (unsigned i = 0; i < out_ports.size(); ++i) {
    auto pname = out_ports[i].name.str();
    auto port_width = mlir::cast<mlir::rflow::OutputType>(out_ports[i].type).getWidth().value_or(1);
    unsigned nc = mlir::rflow::analysis::countInstanceOutputConnections(instance_name_, i, parent_block);
    stream << llvm::formatv("    LF_CHILD_OUTPUT_CONNECTIONS({0}, {1}, {2}, {3}, {4});\n", instance_name_, pname,
                            bank_width_, port_width, nc);
    // Parent reactions triggered by, or observing, this child output.
    using mlir::rflow::analysis::ReactionRole;
    auto effects = mlir::rflow::analysis::countChildPortReactions(instance_op_, i, true, ReactionRole::Source);
    auto observers = mlir::rflow::analysis::countChildPortReactions(instance_op_, i, true, ReactionRole::Observer);
    stream << llvm::formatv("    LF_CHILD_OUTPUT_EFFECTS({0}, {1}, {2}, {3}, {4});\n", instance_name_, pname,
                            bank_width_, port_width, effects);
    stream << llvm::formatv("    LF_CHILD_OUTPUT_OBSERVERS({0}, {1}, {2}, {3}, {4});\n", instance_name_, pname,
                            bank_width_, port_width, observers);
  }
  auto in_ports = resolved_reactor_op_.getInputPorts();
  for (unsigned i = 0; i < in_ports.size(); ++i) {
    auto port_width = mlir::cast<mlir::rflow::InputType>(in_ports[i].type).getWidth().value_or(1);
    // Parent reactions that write this child input.
    auto sources = mlir::rflow::analysis::countChildPortReactions(instance_op_, i, false,
                                                                  mlir::rflow::analysis::ReactionRole::Effect);
    stream << llvm::formatv("    LF_CHILD_INPUT_SOURCES({0}, {1}, {2}, {3}, {4});\n", instance_name_,
                            in_ports[i].name.str(), bank_width_, port_width, sources);
  }
  stream << "\n";

  return mlir::success();
}

auto CodeGenInstance::generate_initialization(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  if (!resolved_reactor_op_) {
    instance_op_.emitError("cannot resolve reactor type '") << reactor_type_ << "'";
    return mlir::failure();
  }

  auto out_ports = resolved_reactor_op_.getOutputPorts();
  auto in_ports = resolved_reactor_op_.getInputPorts();
  llvm::SmallVector<std::string> parameterArguments;
  for (auto argument : instance_op_.getArguments()) {
    auto expression = getCArgument(argument, instance_op_);
    if (!expression) {
      instance_op_.emitError("cannot lower parameter operand to a C constructor argument");
      return mlir::failure();
    }
    parameterArguments.push_back(*expression);
  }
  stream << "\n"; // TODO: temporary fix

  for (auto& out : out_ports)
    stream << llvm::formatv("    LF_DEFINE_CHILD_OUTPUT_ARGS({0}, {1}, {2}, {3});\n", instance_name_, out.name.str(),
                            bank_width_, mlir::cast<mlir::rflow::OutputType>(out.type).getWidth().value_or(1));
  for (auto& in : in_ports)
    stream << llvm::formatv("    LF_DEFINE_CHILD_INPUT_ARGS({0}, {1}, {2}, {3});\n", instance_name_, in.name.str(),
                            bank_width_, mlir::cast<mlir::rflow::InputType>(in.type).getWidth().value_or(1));

  if (parameterArguments.empty() && out_ports.empty() && in_ports.empty()) {
    stream << llvm::formatv("    LF_INITIALIZE_CHILD_REACTOR(Reactor_{0}, {1}, {2});\n", reactor_type_, instance_name_,
                            bank_width_);
    return mlir::success();
  }

  stream << llvm::formatv("    LF_INITIALIZE_CHILD_REACTOR_WITH_PARAMETERS(Reactor_{0}, {1}, {2}", reactor_type_,
                          instance_name_, bank_width_);
  for (auto& argument : parameterArguments)
    stream << llvm::formatv(", {0}", argument);
  for (auto& out : out_ports)
    stream << llvm::formatv(", _{0}_{1}_args[i]", instance_name_, out.name.str());
  for (auto& in : in_ports)
    stream << llvm::formatv(", _{0}_{1}_args[i]", instance_name_, in.name.str());
  stream << ");\n";

  return mlir::success();
}

auto CodeGenInstance::needs_folders() noexcept -> bool {
  if (!resolved_reactor_op_)
    return false;
  return mlir::rflow::analysis::countInstances(resolved_reactor_op_) > 0;
}

auto CodeGenInstance::generate_include(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  if (needs_folders()) {
    stream << llvm::formatv("#include \"./{0}/{1}.h\"\n", instance_name_, instance_name_);
  } else {
    stream << llvm::formatv("#include \"{0}/{1}.h\"\n", base_path_.filename(), reactor_type_);
  }
  return mlir::success();
}

auto CodeGenInstance::generate_child() -> mlir::LogicalResult {
  if (!resolved_reactor_op_) {
    instance_op_.emitError("cannot resolve reactor type '") << reactor_type_ << "'";
    return mlir::failure();
  }

  auto base_path = base_path_;
  if (mlir::rflow::analysis::countInstances(resolved_reactor_op_) > 0) {
    base_path.append(resolved_reactor_op_.getSymName().str());
    std::filesystem::create_directories(base_path);
  }
  for (auto preamble : rflow_context_->get_module_op().getOps<mlir::rflow::PreambleOp>()) {
    auto preamble_generator = CodeGenPreamble(preamble, rflow_context_, base_path_);
    preamble_generator.generate();
  }

  auto reactor_generator = CodeGenReactor(resolved_reactor_op_, instance_op_, rflow_context_, base_path);
  RETURN_IF_FAILED(reactor_generator.generate_header_file());
  RETURN_IF_FAILED(reactor_generator.generate_c_file());
  RETURN_IF_FAILED(reactor_generator.generate_children());

  return mlir::success();
}
