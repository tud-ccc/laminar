//
// Created by tanneberger on 5/27/26.
//

#include "rflow-mlir/Target/RFlowToReactorUC/elements/federate.hpp"

#include "rflow-analysis/elements/instance.hpp"
#include "rflow-mlir/Target/RFlowToReactorUC/elements/cmake.hpp"
#include "rflow-mlir/Target/RFlowToReactorUC/elements/entry_point.hpp"
#include "rflow-mlir/Target/RFlowToReactorUC/elements/instance.hpp"
#include "rflow-mlir/Target/RFlowToReactorUC/elements/make.hpp"

#include "llvm/Support/Debug.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/FormatVariadic.h"
#include "llvm/Support/raw_ostream.h"

#define DEBUG_TYPE "rflow-codegen"

auto CodeGenFederate::generate() -> mlir::LogicalResult {
  LLVM_DEBUG(llvm::dbgs() << "Generating federate '" << federate_name_ << "' at " << base_path_.string() << "\n");
  std::filesystem::create_directories(base_path_);

  auto instance_generator = CodeGenInstance(instance_op_, rflow_context_, base_path_);
  RETURN_IF_FAILED(instance_generator.generate_child());

  RETURN_IF_FAILED(generate_lf_start_h());
  RETURN_IF_FAILED(generate_lf_start_c());

  auto makefile_generator = CodeGenMakefile(rflow_context_);
  RETURN_IF_FAILED(makefile_generator.generate(federate_name_));

  auto cmakefile_generator = CodeGenCMakefile(rflow_context_);
  RETURN_IF_FAILED(cmakefile_generator.generate(federate_name_));

  auto entry_point = CodeGenEntryPoint(instance_op_, rflow_context_, base_path_);
  RETURN_IF_FAILED(entry_point.generate_cmakelists());
  RETURN_IF_FAILED(entry_point.generate_lf_main());

  rflow_context_->reset();
  return mlir::success();
}

auto CodeGenFederate::generate_lf_start_c() -> mlir::LogicalResult {
  auto base_path = base_path_;
  auto lf_start_path = base_path.append("lf_start.c");
  LLVM_DEBUG(llvm::dbgs() << "Generating: " << lf_start_path.string() << "\n");

  std::error_code ec;
  llvm::raw_fd_ostream lf_start_file(lf_start_path.string(), ec, llvm::sys::fs::OF_Text);

  if (ec) {
    instance_op_.emitError("cannot create output file '") << lf_start_path.string() << "': " << ec.message();
    return mlir::failure();
  }

  auto number_of_reactions =
      mlir::rflow::analysis::countContainedReactions(instance_op_, rflow_context_->get_module_op());
  auto number_of_events = mlir::rflow::analysis::countContainedEvents(instance_op_, rflow_context_->get_module_op());
  number_of_events += 2; // Account for Number of Connections for deployment Reactor
  auto reactor_name = reactor_op_.getSymName();

  lf_start_file << "#include \"reactor-uc/reactor-uc.h\"\n";
  lf_start_file << "#include \"reactor-uc/schedulers/dynamic/scheduler.h\"\n";
  if (mlir::rflow::analysis::countInstances(reactor_op_) > 0)
    lf_start_file << llvm::formatv("#include \"{0}/{0}.h\"\n", reactor_name);
  else
    lf_start_file << llvm::formatv("#include \"{0}.h\"\n", reactor_name);
  lf_start_file << llvm::formatv("static Reactor_{0} main_reactor;\n", reactor_name);
  lf_start_file << "static Environment lf_environment;\n";
  lf_start_file << "Environment *_lf_environment = &lf_environment;\n";
  lf_start_file << "// Define queues used by scheduler\n";
  lf_start_file << llvm::formatv("LF_DEFINE_EVENT_QUEUE(Main_EventQueue, {0})\n", number_of_events);
  lf_start_file << llvm::formatv("LF_DEFINE_EVENT_QUEUE(Main_SystemEventQueue, {0})\n", 0);
  lf_start_file << llvm::formatv("LF_DEFINE_REACTION_QUEUE(Main_ReactionQueue, {0})\n", number_of_reactions);
  lf_start_file << "static DynamicScheduler _scheduler;\n";
  lf_start_file << "static Scheduler* scheduler = &_scheduler.super;\n";
  lf_start_file << "void lf_exit(void) {\n";
  lf_start_file << "  Environment_free(&lf_environment);\n";
  lf_start_file << "}\n";
  lf_start_file << "void lf_start(void) {\n";
  lf_start_file << "  // Define queues used by scheduler\n";
  lf_start_file << llvm::formatv("  LF_INITIALIZE_EVENT_QUEUE(Main_EventQueue, {0})\n", number_of_events);
  lf_start_file << llvm::formatv("  LF_INITIALIZE_EVENT_QUEUE(Main_SystemEventQueue, {0})\n", 0);
  lf_start_file << llvm::formatv("  LF_INITIALIZE_REACTION_QUEUE(Main_ReactionQueue, {0})\n", number_of_reactions);
  lf_start_file << llvm::formatv("  DynamicScheduler_ctor(&_scheduler, _lf_environment, &Main_EventQueue.super, "
                                 "&Main_SystemEventQueue.super, &Main_ReactionQueue.super, FOREVER, false);\n");
  lf_start_file << llvm::formatv("  Environment_ctor(&lf_environment, (Reactor *)&main_reactor, scheduler, false);\n");
  lf_start_file << llvm::formatv("  Reactor_{}_ctor(&main_reactor, NULL, _lf_environment);\n", reactor_name);
  lf_start_file << "  _lf_environment->assemble(_lf_environment);\n";
  lf_start_file << "  _lf_environment->start(_lf_environment);\n";
  lf_start_file << "  lf_exit();\n";
  lf_start_file << "}\n";

  return mlir::success();
}
auto CodeGenFederate::generate_lf_start_h() -> mlir::LogicalResult {
  auto base_path = base_path_;
  auto lf_start_path = base_path.append("lf_start.h");
  LLVM_DEBUG(llvm::dbgs() << "Generating: " << lf_start_path.string() << "\n");

  std::error_code ec;
  llvm::raw_fd_ostream lf_start_file(lf_start_path.string(), ec, llvm::sys::fs::OF_Text);

  if (ec) {
    instance_op_.emitError("cannot create output file '") << lf_start_path.string() << "': " << ec.message();
    return mlir::failure();
  }

  lf_start_file << "#ifndef REACTOR_UC_LF_MAIN_H\n";
  lf_start_file << "#define REACTOR_UC_LF_MAIN_H\n";
  lf_start_file << "void lf_start(void);\n";
  lf_start_file << "#endif //REACTOR_UC_LF_MAIN_H";

  return mlir::success();
}
