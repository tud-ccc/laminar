#ifndef RFLOW_MLIR_CODE_GENERATOR_HPP
#define RFLOW_MLIR_CODE_GENERATOR_HPP

#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"

#include <filesystem>
#include <memory>
#include <utility>
#include <vector>

class RFlowContext {
private:
  mlir::ModuleOp module_op_{};

  std::vector<std::filesystem::path> source_files_;
  std::vector<std::filesystem::path> header_files;
  std::filesystem::path base_path_;
  bool is_federated_;

public:
  explicit RFlowContext(mlir::ModuleOp& module_op, std::filesystem::path base_path)
      : module_op_(module_op)
      , base_path_(std::move(base_path)) {

      };

  void reset();
  void register_source_file(const std::filesystem::path& source_file);
  void register_header_file(const std::filesystem::path& header_file);
  auto get_module_op() -> mlir::ModuleOp;
  auto get_base_path() -> std::filesystem::path;
  auto get_source_files() -> std::vector<std::filesystem::path>;

  [[nodiscard]] auto is_federated() const noexcept -> bool { return is_federated_; }
  void set_is_federated(bool is_federated) noexcept { is_federated_ = is_federated; }
};

#endif // RFLOW_MLIR_CODE_GENERATOR_HPP
