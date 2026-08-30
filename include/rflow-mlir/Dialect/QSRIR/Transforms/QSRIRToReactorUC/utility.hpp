//
// Created by tanneberger on 8/30/26.
//

#ifndef RFLOW_MLIR_QSRIRTOREACTORUC_UTILITY_HPP
#define RFLOW_MLIR_QSRIRTOREACTORUC_UTILITY_HPP

#include "mlir/Dialect/Arith/IR/Arith.h"
#include "rflow-mlir/Dialect/QSRIR/IR/QSRIROps.h"
#include <llvm/Support/raw_ostream.h>
#include <optional>
#include <string>

template <class T> class ReactorUCLowering {
public:
  virtual ~ReactorUCLowering() = default;
  virtual void emitReactorUCInstruction(T op, llvm::raw_ostream& stream) = 0;
};

// Recursively fold an SSA value to a compile-time i64 constant.
// Returns nullopt if the value is not statically known.
inline std::optional<int64_t> foldToConstant(mlir::Value val) {
  if (auto c = val.getDefiningOp<mlir::arith::ConstantOp>()) {
    if (auto int_attr = mlir::dyn_cast<mlir::IntegerAttr>(c.getValue()))
      return int_attr.getInt();
  }
  if (auto add = val.getDefiningOp<mlir::arith::AddIOp>()) {
    auto lhs = foldToConstant(add.getLhs());
    auto rhs = foldToConstant(add.getRhs());
    if (lhs && rhs)
      return *lhs + *rhs;
  }
  return std::nullopt;
}

// Extract the sync-point symbol name from a value produced by GetSyncPointOp.
inline llvm::StringRef syncSymFrom(mlir::Value val) {
  if (auto sp_op = val.getDefiningOp<mlir::qsrir::GetSyncPointOp>())
    return sp_op.getSyncPoint();
  return {};
}

// Convert a QSRIR function name to the C reactor-path prefix.
//   "source_reaction0"   → "main_reactor.source->reaction0"
//   "r1_reaction0"       → "main_reactor.r1->reaction0"
//   "a_b_reaction_1"     → "main_reactor.a->b->reaction_1"
// The split point is the LAST occurrence of "_reaction" in the name.
inline std::string reactionFuncNameToCPath(llvm::StringRef func_name) {
  auto pos = func_name.rfind("_reaction");
  if (pos == llvm::StringRef::npos)
    return "main_reactor." + func_name.str() + "->";

  llvm::StringRef prefix = func_name.substr(0, pos);
  llvm::StringRef reaction = func_name.substr(pos + 1); // skip leading '_'

  std::string c_path = "main_reactor.";
  std::string prefix_str = prefix.str();
  size_t start = 0;
  bool first = true;
  for (size_t i = 0; i <= prefix_str.size(); i++) {
    if (i == prefix_str.size() || prefix_str[i] == '_') {
      auto part = prefix_str.substr(start, i - start);
      if (!part.empty()) {
        c_path += first ? part : ("->" + part);
        first = false;
      }
      start = i + 1;
    }
  }
  c_path += "->" + reaction.str();
  return c_path;
}

#endif // RFLOW_MLIR_QSRIRTOREACTORUC_UTILITY_HPP
