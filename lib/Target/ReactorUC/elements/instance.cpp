//
// Created by tanneberger on 5/7/26.
//

#include "rflow-mlir/Target/ReactorUC/elements/instance.hpp"

#include "rflow-mlir/Target/ReactorUC/elements/reactor.hpp"

#include "mlir/IR/SymbolTable.h"
#include "llvm/Support/FormatVariadic.h"

auto CodeGenInstance::generate_struct(llvm::raw_ostream& stream) -> mlir::LogicalResult { return mlir::success(); }

auto CodeGenInstance::generate_constructor(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  // Instance reactor constructors are defined in the reactor's own source file
  stream << "";
  return mlir::success();
}

auto CodeGenInstance::generate_instantiation(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  stream << llvm::formatv("LF_CHILD_REACTOR_INSTANCE(Reactor_{0}, {1}, {2});\n", reactor_type_, instance_name_,
                          bank_width_);
  return mlir::success();
}

auto CodeGenInstance::generate_initialization(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  mlir::SymbolTable symbol_table(rflow_context_->get_module_op());
  auto* resolved = symbol_table.lookup(reactor_type_);
  auto reactor_op = llvm::dyn_cast_or_null<mlir::rflow::ReactorOp>(resolved);
  if (!reactor_op) {
    instance_op_.emitError("cannot resolve reactor type '") << reactor_type_ << "'";
    return mlir::failure();
  }

  auto out_ports = reactor_op.getOutputPorts();
  auto in_ports = reactor_op.getInputPorts();

  for (auto& out : out_ports)
    stream << llvm::formatv("LF_DEFINE_CHILD_OUTPUT_ARGS({0}, {1}, {2}, 1);\n", instance_name_, out.name.str(),
                            bank_width_);
  for (auto& in : in_ports)
    stream << llvm::formatv("LF_DEFINE_CHILD_INPUT_ARGS({0}, {1}, {2}, 1);\n", instance_name_, in.name.str(),
                            bank_width_);

  stream << llvm::formatv("LF_INITIALIZE_CHILD_REACTOR_WITH_PARAMETERS(Reactor_{0}, {1}, {2}", reactor_type_,
                          instance_name_, bank_width_);
  for (auto& out : out_ports)
    stream << llvm::formatv(", _{0}_{1}_args[i]", instance_name_, out.name.str());
  for (auto& in : in_ports)
    stream << llvm::formatv(", _{0}_{1}_args[i]", instance_name_, in.name.str());
  stream << ")\n";

  return mlir::success();
}

auto CodeGenInstance::needs_folders() noexcept -> bool {
  auto target_reference = instance_op_.getReactorTypeAttr();
  mlir::SymbolTable symbolTable(rflow_context_->get_module_op());
  mlir::Operation* resolvedOp = symbolTable.lookup(target_reference.getValue());

  if (auto reactor_op = llvm::dyn_cast_or_null<mlir::rflow::ReactorOp>(resolvedOp)) {
    return mlir::rflow::analysis::countInstances(reactor_op) > 0;
  } else {
    return false;
  }
}
auto CodeGenInstance::generate_include(llvm::raw_ostream& stream) -> mlir::LogicalResult {
  if (needs_folders()) {
    stream << llvm::formatv("#include \"./{0}/{1}.h\"\n", instance_name_, instance_name_);
  } else {
    stream << llvm::formatv("#include \"./{0}.h\"\n", instance_name_);
  }

  return mlir::success();
}

auto CodeGenInstance::generate_child() -> mlir::LogicalResult {
  auto target_reference = instance_op_.getReactorTypeAttr();
  mlir::SymbolTable symbolTable(rflow_context_->get_module_op());
  mlir::Operation* resolvedOp = symbolTable.lookup(target_reference.getValue());

  auto reactor_op = llvm::dyn_cast_or_null<mlir::rflow::ReactorOp>(resolvedOp);
  if (!reactor_op) {
    instance_op_.emitError("cannot resolve reactor type '") << target_reference.getValue() << "'";
    return mlir::failure();
  }

  std::size_t number_of_child_instances = mlir::rflow::analysis::countInstances(reactor_op);
  auto base_path = base_path_;

  if (number_of_child_instances > 0) {
    base_path.append(instance_op_.getSymName().str());
    std::filesystem::create_directories(base_path);
  }

  auto reactor_generator = CodeGenReactor(reactor_op, instance_op_, rflow_context_, base_path);
  RETURN_IF_FAILED(reactor_generator.generate_header_file());
  RETURN_IF_FAILED(reactor_generator.generate_c_file());
  RETURN_IF_FAILED(reactor_generator.generate_children());

  return mlir::success();
}
