#include "rflow-mlir/Target/RFlowToReactorUC/elements/preamble.hpp"

#include "llvm/Support/Debug.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/FormatVariadic.h"
#include "llvm/Support/raw_ostream.h"
#include <llvm/ADT/STLExtras.h>
#include <mlir/IR/BuiltinAttributeInterfaces.h>
#include <mlir/IR/BuiltinTypeInterfaces.h>
#include <mlir/IR/BuiltinTypes.h>
#include <string>
#define DEBUG_TYPE "rflow-codegen"

auto CodeGenPreamble::generate_struct(llvm::raw_ostream&) -> mlir::LogicalResult { return mlir::success(); }

auto CodeGenPreamble::generate_constructor(llvm::raw_ostream&) -> mlir::LogicalResult { return mlir::success(); }

auto CodeGenPreamble::generate_instantiation(llvm::raw_ostream&) -> mlir::LogicalResult { return mlir::success(); }

auto CodeGenPreamble::generate_initialization(llvm::raw_ostream&) -> mlir::LogicalResult { return mlir::success(); }

auto CodeGenPreamble::generate() -> mlir::LogicalResult {
  auto base_path = base_path_;
  std::string capitalized_name = base_path_.filename();
  auto header_file_path = base_path.append("_lf_preamble.h");
  rflow_context_->register_header_file(header_file_path);
  LLVM_DEBUG(llvm::dbgs() << "Generating: " << header_file_path.string() << "\n");

  std::error_code ec;
  llvm::raw_fd_ostream header_file(header_file_path.string(), ec, llvm::sys::fs::OF_Text);

  if (ec) {
    return mlir::failure();
  }

  std::ranges::transform(capitalized_name, capitalized_name.begin(), ::toupper);

  header_file << llvm::formatv("#ifndef LFC_GEN_{0}_PREAMBLE_H", capitalized_name) << "\n"
              << llvm::formatv("#define LFC_GEN_{0}_PREAMBLE_H", capitalized_name) << "\n\n\n"
              << "#include \"reactor-uc/reactor-uc.h\"\n";

  header_file << "// Start of the user Preamble code\n";
  if (mlir::ElementsAttr attr = preamble_op_.getSourceblockAttr()) {
    if (auto denseResource = dyn_cast<mlir::DenseResourceElementsAttr>(attr)) {
      auto blob = denseResource.getData();
      header_file << llvm::StringRef(blob.data(), blob.size());
    }
  }
  header_file << "\n";
  header_file << llvm::formatv("#endif // LFC_GEN_{0}_H", capitalized_name);

  return mlir::success();
}
