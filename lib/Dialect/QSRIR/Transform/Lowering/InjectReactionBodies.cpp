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

#define GEN_PASS_DECL_INJECTREACTIONBODIES
#include "rflow-mlir/Dialect/QSRIR/Transforms/Passes.h.inc"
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

      // 3a: collect globals and external func declarations referenced inside
      // this function body that are not yet present in the current module.
      llvm::SmallVector<mlir::LLVM::GlobalOp> needed_globals;
      llvm::SmallVector<mlir::LLVM::LLVMFuncOp> needed_extern_funcs;
      src_func->walk([&](mlir::Operation* op) {
        for (auto& attr : op->getAttrs()) {
          auto sym = mlir::dyn_cast<mlir::FlatSymbolRefAttr>(attr.getValue());
          if (!sym)
            continue;
          if (current_syms.lookup(sym.getValue()))
            continue; // already in the current module
          if (auto global = mlir::SymbolTable::lookupNearestSymbolFrom<mlir::LLVM::GlobalOp>(bodies_mod, sym))
            needed_globals.push_back(global);
          else if (auto ext_fn = mlir::SymbolTable::lookupNearestSymbolFrom<mlir::LLVM::LLVMFuncOp>(bodies_mod, sym);
                   ext_fn && ext_fn.isExternal())
            needed_extern_funcs.push_back(ext_fn);
        }
      });

      // 3b: clone required globals and external declarations into the current
      // module. Use a fresh SymbolTable to see changes from earlier iterations.
      mlir::SymbolTable live_syms(module_op);
      builder.setInsertionPointToStart(module_op.getBody());
      mlir::IRMapping global_map;
      for (auto global : needed_globals) {
        if (!live_syms.lookup(global.getSymName()))
          builder.clone(*global, global_map);
      }
      for (auto ext_fn : needed_extern_funcs) {
        if (!live_syms.lookup(ext_fn.getSymName()))
          builder.clone(*ext_fn, global_map);
      }

      // 3c: erase the declaration and clone the definition in its place.
      // builder.clone() inserts the new op at the current insertion point;
      // existing.erase() removes the old declaration afterwards.
      builder.setInsertionPoint(existing);
      mlir::IRMapping func_map;
      builder.clone(*src_func, func_map);
      existing.erase();
    });
  }
};

} // namespace

std::unique_ptr<mlir::Pass> createInjectReactionBodiesPass() { return std::make_unique<InjectReactionBodiesPass>(); }

} // namespace qsrir
} // namespace mlir
