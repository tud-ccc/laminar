//
// Created by tanneberger on 5/4/26.
//

#include "rflow-mlir/Target/ReactorUC/elements/reactor.hpp"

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
#include "clang/Format/Format.h"
#include "clang/Tooling/Core/Replacement.h"
#include <string>
#define DEBUG_TYPE "rflow-codegen"

llvm::LogicalResult runCinmPipelineOnFile(std::string filename, std::string output_path);
auto CodeGenReactor::analyze() -> mlir::LogicalResult {
  // Parameter definitions come from the instantiation site and must be
  // collected before parameter generators are created.
  std::map<std::string, std::string> parameter_definitions;
  // TODO: resolve parameter_definitions from walk?? or just convert to emit-c and use??
  for (auto parameter : instance_op_.getArguments()) {
    if (auto def_op = dyn_cast<mlir::arith::ConstantOp>(parameter.getDefiningOp()))
      if (auto def_op_name = dyn_cast<mlir::NameLoc>(def_op.getLoc()))
        if (auto def_op_typed_attr = dyn_cast<mlir::TypedAttr>(def_op.getValue()))
          if (auto def_op_typed_attr_type = def_op_typed_attr.getType();
              llvm::isa<mlir::IntegerType, mlir::FloatType, mlir::IndexType>(def_op_typed_attr_type)) {
            std::string value_str =
                llvm::TypeSwitch<mlir::Attribute&, std::string>(def_op_typed_attr)
                    .Case<mlir::IntegerAttr>([](mlir::IntegerAttr intAttr) { return std::to_string(intAttr.getInt()); })
                    .Case<mlir::FloatAttr>(
                        [](mlir::FloatAttr floatAttr) { return std::to_string(floatAttr.getValue().convertToFloat()); })
                    .Default([](mlir::Attribute) {
                      llvm_unreachable("Unexpected Attribute Type");
                      return "";
                    });
            parameter_generators_.push_back(std::make_unique<CodeGenParameter>(
                rflow_context_, def_op_name.getName().str(), to_c_type(def_op_typed_attr_type), value_str));
          }
  }

  // Ports are block arguments, not ops — collect them directly.
  for (auto& port : reactor_op_.getInputPorts())
    input_generators_.push_back(std::make_unique<CodeGenInput>(port, reactor_op_, rflow_context_));
  for (auto& port : reactor_op_.getOutputPorts())
    output_generators_.push_back(std::make_unique<CodeGenOutput>(port, reactor_op_, rflow_context_));

  // Collect parameter ops separately so we can create their generators after
  // the main sweep (they need parameter_definitions which is already built).
  std::vector<mlir::rflow::ParameterOp> param_ops;

  for (auto& operation : reactor_op_.getOps()) {
    llvm::TypeSwitch<mlir::Operation*>(&operation)
        .Case<mlir::rflow::ActionOp>(
            [&](auto op) { action_generators_.push_back(std::make_unique<CodeGenAction>(op, rflow_context_)); })
        .Case<mlir::rflow::TimerOp>(
            [&](auto op) { timer_generators_.push_back(std::make_unique<CodeGenTimer>(op, rflow_context_)); })
        .Case<mlir::rflow::ReactionOp>(
            [&](auto op) { reaction_generators_.push_back(std::make_unique<CodeGenReaction>(op, rflow_context_)); })
        .Case<mlir::rflow::StateOp>([&](auto op) {
          state_generators_.push_back(std::make_unique<CodeGenState>(op, instance_op_, rflow_context_));
        })
        .Case<mlir::rflow::StartupOp>(
            [&](auto op) { startup_generators_.push_back(std::make_unique<CodeGenStartup>(op, rflow_context_)); })
        .Case<mlir::rflow::InstanceOp>([&](auto op) {
          instance_generators_.push_back(std::make_unique<CodeGenInstance>(op, rflow_context_, base_path_));
        })
        .Case<mlir::rflow::ConnectOp>(
            [&](auto op) { connect_generators_.push_back(std::make_unique<CodeGenConnect>(op, rflow_context_)); })
        .Case<mlir::rflow::ParameterOp>([&](auto op) { param_ops.push_back(op); })
        .Case<mlir::arith::ConstantOp>([](auto) { (void)0; })
        .Default([&](mlir::Operation* op) {
          op->emitWarning("unhandled op in reactor body: '") << op->getName().getStringRef() << "'";
        });
  }

  /*for (auto& param_op : param_ops) {
    auto name = mlir::dyn_cast<mlir::NameLoc>(param_op.getLoc()).getName().str();
    if (!parameter_definitions.contains(name)) {
      param_op.emitError("unknown parameter '") << name << "' has no definition at instantiation site";
      return mlir::failure();
    }
    parameter_generators_.push_back(std::make_unique<CodeGenParameter>(rflow_context_, parameter_definitions.at(name)));
  }*/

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

  int unique_id = -1;
  for (auto& gen : connect_generators_) {
    if (gen->unique_id != unique_id) {
      RETURN_IF_FAILED(gen->generate_struct(comp_os));
      reactor_os << "    ";
      RETURN_IF_FAILED(gen->generate_instantiation(reactor_os));
      unique_id = gen->unique_id;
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

  if (out_ports.empty() && in_ports.empty()) {
    stream << llvm::formatv("LF_REACTOR_CTOR_SIGNATURE(Reactor_{0})", reactor_name_) << " {\n";
  } else {
    stream << llvm::formatv("LF_REACTOR_CTOR_SIGNATURE_WITH_PARAMETERS(Reactor_{0}", reactor_name_);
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
    // TODO: Needs to be changed once ir file is not the input , but the LF file
    if (auto backend = gen->reaction_op_->getAttrOfType<mlir::StringAttr>("backend.0")) {
      if (backend.getValue().str() == "alpine") {
        if (auto kernel = gen->reaction_op_->getAttrOfType<mlir::StringAttr>("backend.kernel")) {
          std::string cinmfilebasepath = "";
          if (auto fileLoc = gen->reaction_op_->getLoc()->findInstanceOf<mlir::FileLineColLoc>())
            cinmfilebasepath = fileLoc.getFilename().str();
          cinmfilebasepath.append(kernel.str());
          runCinmPipelineOnFile(cinmfilebasepath, base_path_);
        }
      }
    }
  }
  for (auto& gen : state_generators_) {
    reactor_os << "    ";
    RETURN_IF_FAILED(gen->generate_initialization(reactor_os));
  }
  for (auto& gen : parameter_generators_) {
    reactor_os << "    ";
    RETURN_IF_FAILED(gen->generate_initialization(reactor_os));
  }
  int unique_id = -1;
  for (auto& gen : connect_generators_) {
    if (gen->unique_id != unique_id) {
      RETURN_IF_FAILED(gen->generate_constructor(comp_os));
      reactor_os << "    ";
      RETURN_IF_FAILED(gen->generate_initialization(reactor_os));
      unique_id = gen->unique_id;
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

  if (out_ports.empty() && in_ports.empty()) {
    stream << llvm::formatv("LF_REACTOR_CTOR_SIGNATURE(Reactor_{0});\n", reactor_name_);
  } else {
    stream << llvm::formatv("LF_REACTOR_CTOR_SIGNATURE_WITH_PARAMETERS(Reactor_{0}", reactor_name_);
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

  c_file << llvm::formatv("#include \"{0}/{1}.h\"\n\n", base_path_.filename(), reactor_name_);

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
