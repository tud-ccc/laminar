

#include "rflow-mlir/Dialect/QSRIR/Transforms/QSRIRToMLIR/utility.hpp"
#include "rflow-mlir/Dialect/QSRIR/Transforms/QSRIRToMLIR/AwaitOp.hpp"
#include "rflow-mlir/Dialect/QSRIR/Transforms/QSRIRToMLIR/DelayUntilOp.hpp"
#include "rflow-mlir/Dialect/QSRIR/Transforms/QSRIRToMLIR/ExecuteOp.hpp"
#include "rflow-mlir/Dialect/QSRIR/Transforms/QSRIRToMLIR/IsSomeOp.hpp"
#include "rflow-mlir/Dialect/QSRIR/Transforms/QSRIRToMLIR/LoadOp.hpp"
#include "rflow-mlir/Dialect/QSRIR/Transforms/QSRIRToMLIR/NeedsExecutionOp.hpp"
#include "rflow-mlir/Dialect/QSRIR/Transforms/QSRIRToMLIR/SignalOp.hpp"
#include "rflow-mlir/Dialect/QSRIR/Transforms/QSRIRToMLIR/StoreOp.hpp"
#include "rflow-mlir/Dialect/QSRIR/Transforms/QSRIRToMLIR/UnwrapOp.hpp"

#include "mlir/Dialect/Arith/IR/Arith.h"
#include "mlir/Dialect/Func/IR/FuncOps.h"
#include "mlir/Dialect/LLVMIR/LLVMDialect.h"
#include "mlir/Dialect/MemRef/IR/MemRef.h"
#include "mlir/Dialect/SCF/IR/SCF.h"
#include "mlir/IR/BuiltinOps.h"
#include "mlir/IR/PatternMatch.h"
#include "mlir/Pass/Pass.h"
#include "mlir/Transforms/GreedyPatternRewriteDriver.h"
#include "rflow-mlir/Dialect/QSRIR/IR/QSRIROps.h"

namespace mlir {
namespace qsrir {

#define GEN_PASS_DEF_QSRIRTOMLIR
#include "rflow-mlir/Dialect/QSRIR/Transforms/Passes.h.inc"

namespace {

class QSRIRToMLIRPass : public impl::QSRIRToMLIRBase<QSRIRToMLIRPass> {
public:
  void runOnOperation() override {
    auto module_op = dyn_cast<mlir::ModuleOp>(getOperation());
    auto* ctx = &getContext();
    mlir::OpBuilder builder(ctx);

    // This lowering of QSRIR to MLIR follows four phases:
    // 1.) Lower ContainerOp and SyncPointOp
    // 2.) Lower Signal & Await, DelayUntil, IsSome, and NeedsExec
    // 3.) Lower als qsrir.option types
    // 4.) Execute, Load, Store

    // Phase 1: Eagerly create memref.global declarations for every
    // ContainerOp/SyncPointOp BEFORE patterns run.
    //
    // The greedy rewriter has no SSA edge between GetContainerOp and
    // ContainerOp, so it never re-queues ContainerOp after GetContainerOp is
    // erased.  Creating the globals up-front means every memref.get_global
    // emitted by a use-site pattern finds a valid global immediately.
    // The QSRIR symbol ops stay alive until Phase 5.
    module_op->walk([&](qsrir::ContainerOp op) {
      builder.setInsertionPoint(op);
      mlir::Location loc = op.getLoc();
      llvm::StringRef sym = op.getSymName();
      mlir::Type elem_ty = op.getTypeParam();
      auto vis = builder.getStringAttr("private");

      memref::GlobalOp::create(builder, loc, (sym + "_data").str(), vis, container_data_type(elem_ty),
                               /*initial_value=*/Attribute{},
                               /*constant=*/false, /*alignment=*/IntegerAttr{});

      auto false_attr = mlir::DenseElementsAttr::get(mlir::RankedTensorType::get({1}, mlir::IntegerType::get(ctx, 1)),
                                                     builder.getBoolAttr(false));
      memref::GlobalOp::create(builder, loc, (sym + "_flag").str(), vis, container_flag_type(ctx), false_attr,
                               /*constant=*/false, /*alignment=*/IntegerAttr{});
    });

    // SyncPointOp uses the SAME symbol name for both the qsrir op and the
    // memref.global, so we must erase the qsrir op immediately to avoid a
    // duplicate-symbol error.  GetSyncPointOp refs remain valid because
    // FlatSymbolRefAttr only stores the name string — the memref.global with
    // the same name satisfies the lookup.
    llvm::SmallVector<mlir::Operation*> sync_to_erase;
    module_op->walk([&](qsrir::SyncPointOp op) {
      builder.setInsertionPoint(op);
      mlir::Location loc = op.getLoc();
      llvm::StringRef sym = op.getSymName();

      auto zero_attr = mlir::DenseElementsAttr::get(mlir::RankedTensorType::get({1}, mlir::IntegerType::get(ctx, 32)),
                                                    builder.getI32IntegerAttr(0));
      memref::GlobalOp::create(builder, loc, sym, builder.getStringAttr("private"), sync_point_counter_type(ctx),
                               zero_attr,
                               /*constant=*/false, /*alignment=*/IntegerAttr{});

      sync_to_erase.push_back(op);
    });

    for (auto* op : sync_to_erase)
      op->erase();

    // Phase 2: Lower all sync/scheduling QSRIR ops to standard dialects.
    // This covers await, signal, is_some, needs_exec, and get_container.
    // Load, store, and execute are deferred to Phase 4 (after reaction bodies
    // are updated in Phase 3).
    mlir::RewritePatternSet phase2_patterns(ctx);
    phase2_patterns.add<NeedsExecLowering, IsSomeOpLowering, AwaitOpLowering, SignalOpLowering, DelayUntilOpLowering>(
        ctx);

    if (failed(mlir::applyPatternsGreedily(module_op, std::move(phase2_patterns))))
      return signalPassFailure();

    // Phase 3: Lower reaction function signatures and all qsrir.none/qsrir.some.
    //
    // Every func.func whose signature contains !qsrir.option<T> is updated to
    // use !llvm.ptr (opaque pointer) instead.  This converts the Option<T>
    // calling convention to a nullable-pointer convention:
    //   Some(v)  -> stack-allocate T, store v, pass the pointer
    //   None     -> pass null (!llvm.mlir.zero)
    //
    // qsrir.none and qsrir.some are lowered everywhere in the module (not only
    // inside reaction bodies) so that all operands of qsrir.execute are already
    // !llvm.ptr before Phase 4 runs.
    auto ptr_ty = mlir::LLVM::LLVMPointerType::get(ctx);

    // 3a: Update reaction function signatures.
    module_op->walk([&](mlir::func::FuncOp func_op) {
      auto func_ty = func_op.getFunctionType();
      bool needs_change = false;

      llvm::SmallVector<mlir::Type> new_args;
      for (auto t : func_ty.getInputs()) {
        if (mlir::isa<mlir::qsrir::OptionType>(t)) {
          new_args.push_back(ptr_ty);
          needs_change = true;
        } else {
          new_args.push_back(t);
        }
      }

      llvm::SmallVector<mlir::Type> new_results;
      for (auto t : func_ty.getResults()) {
        if (mlir::isa<mlir::qsrir::OptionType>(t)) {
          new_results.push_back(ptr_ty);
          needs_change = true;
        } else {
          new_results.push_back(t);
        }
      }

      if (!needs_change)
        return;

      func_op.setType(builder.getFunctionType(new_args, new_results));

      // Declarations have an empty body region — only definitions have block args to update.
      if (func_op.getBody().empty())
        return;

      // Update block argument types to match the new signature.
      auto& entry_block = func_op.getBody().front();
      for (unsigned i = 0; i < entry_block.getNumArguments(); ++i) {
        auto arg = entry_block.getArgument(i);
        if (mlir::isa<mlir::qsrir::OptionType>(arg.getType()))
          arg.setType(ptr_ty);
      }
    });

    // 3b: Lower qsrir.none -> llvm.mlir.zero : !llvm.ptr everywhere.
    llvm::SmallVector<mlir::qsrir::NoneOp> none_ops;
    module_op->walk([&](mlir::qsrir::NoneOp op) { none_ops.push_back(op); });
    for (auto op : none_ops) {
      builder.setInsertionPoint(op);
      auto zero = mlir::LLVM::ZeroOp::create(builder, op.getLoc(), ptr_ty);
      op.replaceAllUsesWith(zero.getResult());
      op.erase();
    }

    // TODO: Figure out what to do with the alloca
    // 3c: Lower qsrir.some %val -> llvm.alloca + llvm.store + pointer everywhere.
    // The alloca is hoisted to the enclosing function entry block so it is not
    // re-executed on each loop iteration (e.g. 1nsec periodic timers run millions
    // of times per second and would overflow the stack without hoisting).
    // The store stays at the original site so the correct value is written each time.
    llvm::SmallVector<mlir::qsrir::SomeOp> some_ops;
    module_op->walk([&](mlir::qsrir::SomeOp op) { some_ops.push_back(op); });
    for (auto op : some_ops) {
      mlir::Location loc = op.getLoc();
      mlir::Value val = op.getVal();
      mlir::Type elem_ty = val.getType();

      // Find the enclosing func::FuncOp entry block.
      mlir::Block* entry_block = nullptr;
      for (mlir::Operation* p = op->getParentOp(); p; p = p->getParentOp()) {
        if (auto fn = mlir::dyn_cast<mlir::func::FuncOp>(p)) {
          if (!fn.getBody().empty())
            entry_block = &fn.getBody().front();
          break;
        }
      }

      if (entry_block && !entry_block->empty())
        builder.setInsertionPoint(&entry_block->front());
      else
        builder.setInsertionPoint(op);

      auto one = mlir::LLVM::ConstantOp::create(builder, loc, mlir::IntegerType::get(ctx, 64), (int64_t)1);
      auto slot = mlir::LLVM::AllocaOp::create(builder, loc, ptr_ty, elem_ty, one.getResult());

      builder.setInsertionPoint(op);
      mlir::LLVM::StoreOp::create(builder, loc, val, slot.getResult());
      op.replaceAllUsesWith(slot.getResult());
      op.erase();
    }

    // Phase 4: Lower qsrir.execute, qsrir.load, and qsrir.store.
    //
    // At this point reaction signatures use !llvm.ptr, and none/some are gone:
    //   - execute  -> func.call with result types from the callee's current signature
    //   - load     -> flag check + scf.if → !llvm.ptr (null or pointer into global data)
    //   - store    -> null check → memref.store to data/flag globals
    //
    // The greedy rewriter handles cascading correctly: when a load is lowered to
    // produce !llvm.ptr, the dependent execute is re-queued; when execute is
    // lowered to func.call with !llvm.ptr results, the dependent store is
    // re-queued and matched by StoreOpLowering.
    mlir::RewritePatternSet phase4_patterns(ctx);
    phase4_patterns.add<ExecuteOpLowering, LoadOpLowering, StoreOpLowering, LoadAndUnwrapLowering>(ctx);

    if (failed(mlir::applyPatternsGreedily(module_op, std::move(phase4_patterns))))
      return signalPassFailure();

    // Phase 5: Erase ContainerOp symbols that became fully unused.
    // Symbols still referenced by un-lowered uses are left for a subsequent
    // DeadContainers pass.
    llvm::SmallVector<mlir::Operation*> to_erase;
    module_op->walk([&](qsrir::ContainerOp op) {
      if (mlir::SymbolTable::symbolKnownUseEmpty(op, module_op))
        to_erase.push_back(op);
    });
    for (auto* op : to_erase)
      op->erase();
  }
};

} // namespace

std::unique_ptr<Pass> createQSRIRToMLIRPass() { return std::make_unique<QSRIRToMLIRPass>(); }

} // namespace qsrir
} // namespace mlir
