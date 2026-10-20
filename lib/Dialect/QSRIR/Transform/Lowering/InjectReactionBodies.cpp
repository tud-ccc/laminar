//
// InjectReactionBodiesPass — merges compiled reaction-body definitions from a
// .ll file into the QSRIR schedule module.
//
// Run after --mlir-to-llvm.  Both modules are then in pure LLVM dialect and
// share the same pointer/integer types, so cloning is straightforward.
//
// Algorithm:
//   1. Parse the .ll file with llvm::parseIRFile → llvm::Module.
//   2. Import it into MLIR via mlir::translateLLVMIRToModule → bodies_mod.
//   3. For each llvm.func definition in bodies_mod whose name matches a
//      declaration (empty body) in the current module:
//      a. Clone all llvm.mlir.global ops from bodies_mod that the function
//         references and that don't already exist in the current module.
//      b. Clone the function (with its body) into the current module and
//         erase the old declaration.
//

#include "mlir/Dialect/DLTI/DLTI.h"
#include "mlir/Dialect/LLVMIR/LLVMDialect.h"
#include "mlir/IR/BuiltinOps.h"
#include "mlir/IR/IRMapping.h"
#include "mlir/IR/SymbolTable.h"
#include "mlir/Pass/Pass.h"
#include "mlir/Target/LLVMIR/Import.h"
#include "rflow-mlir/Dialect/QSRIR/Transforms/Passes.h"

#include "llvm/IR/LLVMContext.h"
#include "llvm/IR/Module.h"
#include "llvm/IRReader/IRReader.h"
#include "llvm/Support/SourceMgr.h"

namespace mlir {
namespace qsrir {

#define GEN_PASS_DEF_INJECTREACTIONBODIES
#include "rflow-mlir/Dialect/QSRIR/Transforms/Passes.h.inc"

namespace {

class InjectReactionBodiesPass : public impl::InjectReactionBodiesBase<InjectReactionBodiesPass> {
public:
  using impl::InjectReactionBodiesBase<InjectReactionBodiesPass>::InjectReactionBodiesBase;

  void runOnOperation() override {
    if (file.empty()) {
      getOperation().emitError("inject-reaction-bodies: no file specified (use file=<path>)");
      return signalPassFailure();
    }

    auto module_op = getOperation();
    auto* ctx = &getContext();

    // Step 1: parse .ll file with LLVM's IR reader.
    llvm::LLVMContext llvm_ctx;
    llvm::SMDiagnostic diag;
    auto llvm_module = llvm::parseIRFile(file, diag, llvm_ctx);
    if (!llvm_module) {
      std::string msg;
      llvm::raw_string_ostream ss(msg);
      diag.print("inject-reaction-bodies", ss);
      module_op.emitError(msg);
      return signalPassFailure();
    }

    // Step 2: import into MLIR LLVM dialect.
    auto bodies_ref = mlir::translateLLVMIRToModule(std::move(llvm_module), ctx,
                                                    /*emitExpensiveWarnings=*/false,
                                                    /*dropDICompositeTypeElements=*/false,
                                                    /*loadAllDialects=*/false);
    if (!bodies_ref) {
      module_op.emitError("inject-reaction-bodies: failed to import LLVM IR into MLIR");
      return signalPassFailure();
    }
    mlir::ModuleOp bodies_mod = *bodies_ref;

    mlir::OpBuilder builder(ctx);

    // Build a symbol table for quick lookup in the current module.
    mlir::SymbolTable current_syms(module_op);

    // Step 3: for each llvm.func definition in the imported module, check if
    // the current module has a matching declaration (no body = external).
    bodies_mod->walk([&](mlir::LLVM::LLVMFuncOp src_func) {
      if (src_func.isExternal())
        return; // skip declarations in the bodies module

      llvm::StringRef name = src_func.getSymName();
      auto existing = current_syms.lookup<mlir::LLVM::LLVMFuncOp>(name);
      if (!existing || !existing.isExternal())
        return; // not present or already has a body — skip

      // 3a: BFS over all symbols transitively referenced from src_func that are
      // not yet in the current module.  We must handle both external declarations
      // (e.g. clock_gettime) and fully-defined helpers (e.g. get_nanoseconds)
      // that live in bodies_mod but have no matching declaration in module_op.
      // Duplicates are prevented by collected_syms so the stale live_syms
      // snapshot can never cause double-cloning (which would crash SymbolTable
      // construction on the next outer-walk iteration).
      llvm::SmallVector<mlir::LLVM::GlobalOp> needed_globals;
      llvm::SmallVector<mlir::LLVM::LLVMFuncOp> needed_funcs;
      llvm::DenseSet<llvm::StringRef> collected_syms;

      auto collect_from = [&](mlir::Operation* root) {
        root->walk([&](mlir::Operation* op) {
          for (auto& attr : op->getAttrs()) {
            auto sym = mlir::dyn_cast<mlir::FlatSymbolRefAttr>(attr.getValue());
            if (!sym)
              continue;
            llvm::StringRef sym_name = sym.getValue();
            if (current_syms.lookup(sym_name))
              continue; // already present in the current module
            if (!collected_syms.insert(sym_name).second)
              continue; // already queued
            if (auto global = mlir::SymbolTable::lookupNearestSymbolFrom<mlir::LLVM::GlobalOp>(bodies_mod, sym))
              needed_globals.push_back(global);
            else if (auto fn = mlir::SymbolTable::lookupNearestSymbolFrom<mlir::LLVM::LLVMFuncOp>(bodies_mod, sym))
              needed_funcs.push_back(fn); // covers both declarations and definitions
          }
        });
      };

      collect_from(src_func);

      // Follow bodies of any defined helpers to pick up their deps too.
      for (size_t i = 0; i < needed_funcs.size(); ++i) {
        if (!needed_funcs[i].isExternal())
          collect_from(needed_funcs[i]);
      }

      // Follow global initializers transitively (e.g. jump tables generated by
      // the optimizer reference other globals that we also need to import).
      for (size_t i = 0; i < needed_globals.size(); ++i)
        collect_from(needed_globals[i]);

      // 3b: clone required globals and functions into the current module.
      // Rebuild live_syms here so it reflects clones from earlier iterations.
      mlir::SymbolTable live_syms(module_op);
      builder.setInsertionPointToStart(module_op.getBody());
      mlir::IRMapping dep_map;
      for (auto global : needed_globals) {
        if (!live_syms.lookup(global.getSymName()))
          builder.clone(*global, dep_map);
      }
      for (auto fn : needed_funcs) {
        if (!live_syms.lookup(fn.getSymName()))
          builder.clone(*fn, dep_map);
      }

      // 3c: replace the declaration with the full definition.
      builder.setInsertionPoint(existing);
      mlir::IRMapping func_map;
      builder.clone(*src_func, func_map);
      existing.erase();
    });
  }
};

} // namespace

std::unique_ptr<mlir::Pass> createInjectReactionBodiesPass() { return std::make_unique<InjectReactionBodiesPass>(); }

std::unique_ptr<mlir::Pass> createInjectReactionBodiesPass(InjectReactionBodiesOptions options) {
  return std::make_unique<InjectReactionBodiesPass>(std::move(options));
}

} // namespace qsrir
} // namespace mlir
