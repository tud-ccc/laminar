#ifndef RFLOW_MLIR_CODE_GENERATOR_HPP
#define RFLOW_MLIR_CODE_GENERATOR_HPP

#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"

#include <filesystem>
#include <iostream>
#include <memory>
#include <utility>
#include <vector>

class RFlowContext {
private:
  mlir::ModuleOp module_op_{};

  std::vector<std::filesystem::path> source_files_;
  std::vector<std::filesystem::path> header_files;
  std::filesystem::path deployment_path_;
  std::filesystem::path source_gen_folder_;
  std::filesystem::path home_path_;
  bool is_federated_;

public:
  explicit RFlowContext(mlir::ModuleOp& module_op, std::filesystem::path deployment_path,
                        std::filesystem::path home_path)
      : module_op_(module_op)
      , deployment_path_(std::move(deployment_path))
      , home_path_(std::move(home_path)) {
    source_gen_folder_ = home_path_;
    source_gen_folder_.append("src-gen");

    std::cout << home_path_ << std::endl;
    std::cout << source_gen_folder_ << std::endl;
    std::cout << deployment_path_ << std::endl;
  };

  void reset();
  void register_source_file(const std::filesystem::path& source_file);
  void register_header_file(const std::filesystem::path& header_file);
  auto get_module_op() -> mlir::ModuleOp;
  auto get_deployment_path() -> std::filesystem::path;
  auto get_src_gen_path() -> std::filesystem::path;
  auto get_home_path() -> std::filesystem::path;
  auto get_source_files(const std::filesystem::path& base_path) -> std::vector<std::filesystem::path>;

  [[nodiscard]] auto is_federated() const noexcept -> bool { return is_federated_; }
  void set_is_federated(bool is_federated) noexcept { is_federated_ = is_federated; }
};

#endif // RFLOW_MLIR_CODE_GENERATOR_HPP
