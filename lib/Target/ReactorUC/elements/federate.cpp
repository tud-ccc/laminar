//
// Created by tanneberger on 5/27/26.
//

#include "rflow-mlir/Target/ReactorUC/elements/federate.hpp"

#include "rflow-analysis/elements/instance.hpp"
#include "rflow-mlir/Target/ReactorUC/elements/cmake.hpp"
#include "rflow-mlir/Target/ReactorUC/elements/instance.hpp"
#include "rflow-mlir/Target/ReactorUC/elements/make.hpp"

#include "llvm/Support/FormatVariadic.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/raw_ostream.h"

#include <fstream>

auto CodeGenFederate::generate() -> code_gen_status {
  std::cout << base_path_ << std::endl;
  std::cout << instance_op_.getSymName().str() << std::endl;
  std::filesystem::create_directories(base_path_);

  auto instance_generator = CodeGenInstance(instance_op_, rflow_context_, base_path_);
  instance_generator.generate_child();

  auto makefile_generator = CodeGenMakefile(rflow_context_);
  makefile_generator.generate(federate_name_);

  auto cmakefile_generator = CodeGenCMakefile(rflow_context_);
  cmakefile_generator.generate(federate_name_);

  generate_lf_start_h();
  generate_lf_start_c();

  rflow_context_->reset();
  return SUCCESS;
}

auto CodeGenFederate::generate_lf_start_c() -> code_gen_status {
  auto base_path = base_path_;
  auto lf_start_path = base_path.append("lf_start.c");
  std::cout << "Generating: " << lf_start_path << "\n";

  std::error_code ec;
  llvm::raw_fd_ostream lf_start_file(lf_start_path.string(), ec, llvm::sys::fs::OF_Text);

  if (ec) {
    llvm::errs() << "Could not open file: " << lf_start_path << " with error: " << ec.message() << "\n";
    llvm::report_fatal_error("Cannot create and open file!");
  }

  auto number_of_reactions =
      mlir::rflow::analysis::countContainedReactions(instance_op_, rflow_context_->get_module_op());
  auto number_of_events = mlir::rflow::analysis::countContainedEvents(instance_op_, rflow_context_->get_module_op());

  lf_start_file << "#include \"reactor-uc/reactor-uc.h\"\n";
  lf_start_file << "#include \"reactor-uc/schedulers/dynamic/scheduler.h\"\n";
  lf_start_file << llvm::formatv("#include \"{0}/{1}.h\"\n", federate_name_, federate_name_);
  lf_start_file << llvm::formatv("static Reactor_{0} main_reactor;\n", federate_name_);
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
                                 "&Main_SystemEventQueue.super, &Main_ReactionQueue.super, MSEC(100), false);\n");
  lf_start_file << llvm::formatv("  Environment_ctor(&lf_environment, (Reactor *)&main_reactor, scheduler, false);\n");
  lf_start_file << "  Reactor_Connections_ctor(&main_reactor, NULL, _lf_environment );\n";
  lf_start_file << "  _lf_environment->assemble(_lf_environment);\n";
  lf_start_file << "  _lf_environment->start(_lf_environment);\n";
  lf_start_file << "  lf_exit();\n";
  lf_start_file << "}\n";

  return SUCCESS;
}
auto CodeGenFederate::generate_lf_start_h() -> code_gen_status {
  auto base_path = base_path_;
  auto lf_start_path = base_path.append("lf_start.h");
  std::cout << "Generating: " << lf_start_path << "\n";

  std::error_code ec;
  llvm::raw_fd_ostream lf_start_file(lf_start_path.string(), ec, llvm::sys::fs::OF_Text);

  if (ec) {
    llvm::errs() << "Could not open file: " << lf_start_path << " with error: " << ec.message() << "\n";
    llvm::report_fatal_error("Cannot create and open file!");
  }

  lf_start_file << "#ifndef REACTOR_UC_LF_MAIN_H\n";
  lf_start_file << "#define REACTOR_UC_LF_MAIN_H\n";
  lf_start_file << "void lf_start(void);\n";
  lf_start_file << "#endif //REACTOR_UC_LF_MAIN_H";

  return SUCCESS;
}
