//
// Created by tanneberger on 5/7/26.
//

#include "rflow-mlir/Target/ReactorUC/elements/instance.hpp"

#include "rflow-mlir/Target/ReactorUC/elements/reactor.hpp"
#include "rflow-mlir/Target/ReactorUC/elements/preamble.hpp"

#include "mlir/IR/SymbolTable.h"
#include "llvm/Support/FormatVariadic.h"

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
    unsigned nc = mlir::rflow::analysis::countInstanceOutputConnections(instance_name_, i, parent_block);
    stream << llvm::formatv("    LF_CHILD_OUTPUT_CONNECTIONS({0}, {1}, {2}, 1, {3});\n", instance_name_, pname,
                            bank_width_, nc);
    stream << llvm::formatv("    LF_CHILD_OUTPUT_EFFECTS({0}, {1}, {2}, 1, 0);\n", instance_name_, pname, bank_width_);
    stream << llvm::formatv("    LF_CHILD_OUTPUT_OBSERVERS({0}, {1}, {2}, 1, 0);\n", instance_name_, pname,
                            bank_width_);
  }
  for (auto& in_port : resolved_reactor_op_.getInputPorts()) {
    stream << llvm::formatv("    LF_CHILD_INPUT_SOURCES({0}, {1}, {2}, 1, 0);\n", instance_name_, in_port.name.str(),
                            bank_width_);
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
  stream << "\n"; // TODO: temporary fix

  for (auto& out : out_ports)
    stream << llvm::formatv("    LF_DEFINE_CHILD_OUTPUT_ARGS({0}, {1}, {2}, 1);\n", instance_name_, out.name.str(),
                            bank_width_);
  for (auto& in : in_ports)
    stream << llvm::formatv("    LF_DEFINE_CHILD_INPUT_ARGS({0}, {1}, {2}, 1);\n", instance_name_, in.name.str(),
                            bank_width_);

  stream << llvm::formatv("    LF_INITIALIZE_CHILD_REACTOR_WITH_PARAMETERS(Reactor_{0}, {1}, {2} ", reactor_type_,
                          instance_name_, bank_width_);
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
