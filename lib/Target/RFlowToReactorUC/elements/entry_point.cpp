//
// Created by tanneberger on 5/4/26.
//

#include "rflow-mlir/Target/RFlowToReactorUC/elements/entry_point.hpp"
#include "llvm/Support/FormatVariadic.h"

#include "rflow-mlir/Target/RFlowToReactorUC/elements/cmake.hpp"

#include "llvm/Support/Debug.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/raw_ostream.h"

#define DEBUG_TYPE "rflow-codegen"

auto CodeGenEntryPoint::generate_lf_main() -> mlir::LogicalResult {
  auto lf_main_path = base_path_;
  lf_main_path.append("lf_main.c");
  LLVM_DEBUG(llvm::dbgs() << "Generating: " << lf_main_path.string() << "\n");

  std::error_code ec;
  llvm::raw_fd_ostream lf_main_file(lf_main_path.string(), ec, llvm::sys::fs::OF_Text);

  if (ec) {
    llvm::errs() << "error: cannot create output file '" << lf_main_path.string() << "': " << ec.message() << "\n";
    return mlir::failure();
  }

  lf_main_file << "#include \"lf_start.h\"\n";
  lf_main_file << "int main(void) {\n";
  lf_main_file << "  lf_start();\n";
  lf_main_file << "  return 0;\n";
  lf_main_file << "}";
  return mlir::success();
}
auto CodeGenEntryPoint::generate_cmakelists() -> mlir::LogicalResult {
  auto lf_main_path = base_path_;
  lf_main_path.append("CMakeLists.txt");
  LLVM_DEBUG(llvm::dbgs() << "Generating: " << lf_main_path.string() << "\n");

  std::error_code ec;
  llvm::raw_fd_ostream cmakelists_file(lf_main_path.string(), ec, llvm::sys::fs::OF_Text);

  if (ec) {
    llvm::errs() << "error: cannot create output file '" << lf_main_path.string() << "': " << ec.message() << "\n";
    return mlir::failure();
  }

  auto main_instance_name = mlir::dyn_cast<mlir::NameLoc>(instance_op_.getLoc()).getName().str();
  auto main_reactor_name = instance_op_.getReactorType().str();

  cmakelists_file << "cmake_minimum_required(VERSION 3.10)\n";
  cmakelists_file << llvm::formatv("project({0} LANGUAGES C)\n", main_reactor_name);
  cmakelists_file << llvm::formatv("set(LF_MAIN_TARGET {0})\n", main_reactor_name);
  cmakelists_file << llvm::formatv("set(SOURCE_FOLDER {0})\n", rflow_context_->get_home_path().string());
  cmakelists_file << "set(CMAKE_BUILD_TYPE Release)\n";
  cmakelists_file << "set(PLATFORM POSIX CACHE STRING \"Target platform\")\n";
  cmakelists_file << "include(${CMAKE_CURRENT_SOURCE_DIR}/Include.cmake)\n";
  cmakelists_file << "add_executable(${LF_MAIN_TARGET} ${LFC_GEN_SOURCES} ${LFC_GEN_MAIN})\n";
  cmakelists_file << "install(TARGETS ${LF_MAIN_TARGET}\n";
  cmakelists_file << "        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}\n";
  cmakelists_file << "        OPTIONAL\n";
  cmakelists_file << ")\n";
  cmakelists_file << "add_compile_definitions(\"LF_LOG_LEVEL_ALL=LF_LOG_LEVEL_DEBUG\")\n";
  cmakelists_file << "add_compile_definitions(${LFC_GEN_COMPILE_DEFS})\n";
  cmakelists_file << "add_subdirectory(${RUNTIME_PATH})\n";
  cmakelists_file << "target_link_libraries(${LF_MAIN_TARGET} PRIVATE reactor-uc)\n";
  cmakelists_file << "target_include_directories(${LF_MAIN_TARGET} PRIVATE ${SOURCE_FOLDER})\n";
  cmakelists_file << "target_include_directories(${LF_MAIN_TARGET} PRIVATE ${LFC_GEN_INCLUDE_DIRS})\n";

  return mlir::success();
}
