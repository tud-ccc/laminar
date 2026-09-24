//
// Created by tanneberger on 5/3/26.
//

#include "rflow-mlir/Target/RFlowToReactorUC/rflow_context.hpp"

#include <fstream>
#include <iostream>

void RFlowContext::reset() {
  source_files_.clear();
  header_files.clear();
}
void RFlowContext::register_source_file(const std::filesystem::path& source_file) {
  source_files_.push_back(source_file);
}

void RFlowContext::register_header_file(const std::filesystem::path& header_file) {
  header_files.push_back(header_file);
}

auto RFlowContext::get_module_op() -> mlir::ModuleOp { return module_op_; }
auto RFlowContext::get_deployment_path() -> std::filesystem::path { return deployment_path_; }
auto RFlowContext::get_src_gen_path() -> std::filesystem::path { return source_gen_folder_; }
auto RFlowContext::get_home_path() -> std::filesystem::path { return home_path_; }

auto RFlowContext::get_source_files(const std::filesystem::path& base_path) -> std::vector<std::filesystem::path> {
  std::vector<std::filesystem::path> relative_source_files;
  for (const auto& source : source_files_) {
    relative_source_files.push_back(std::filesystem::relative(source, base_path));
  }
  return relative_source_files;
}