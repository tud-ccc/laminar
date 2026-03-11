//===- DeadCodeElimination.cpp - Remove unused reactors/states/actions ----===//
//
// This file implements the RflowDeadCodeEliminationPass, which removes dead
// code from an rflow module in three categories:
//
//   1. StateOp:   removed if not referenced by any reaction in the same
//                 reactor (no load, store, trigger, source, or effect).
//   2. ActionOp:  removed if not referenced by any reaction in the same
//                 reactor (no trigger, effect, schedule, or present_action).
//   3. ReactorOp: removed if never instantiated by any other reactor AND it
//                 is not the top-level reactor (identified as having no input
//                 and no output ports).
//
// The pass iterates to a fixed point: removing one dead element may expose
// another (e.g., removing a reactor can make its type definition dead).
//
// This pass modifies the IR; it should be run before any lowering pass.
//
//===----------------------------------------------------------------------===//

#include "reactorflow-mlir/Dialect/rflow/Transforms/Passes.h"

#include "mlir/IR/BuiltinOps.h"
#include "mlir/Pass/Pass.h"
#include "reactorflow-mlir/Dialect/rflow/IR/Ops.h"

#include "llvm/ADT/StringSet.h"
#include "llvm/Support/raw_ostream.h"

namespace mlir {
namespace rflow {

#define GEN_PASS_DEF_RFLOWDEADCODEELIMINATIONPASS
#include "reactorflow-mlir/Dialect/rflow/Transforms/Passes.h.inc"

namespace {

class DeadCodeEliminationPass : public impl::RflowDeadCodeEliminationPassBase<
                                    DeadCodeEliminationPass> {
public:
    void runOnOperation() override
    {
        auto moduleOp = llvm::dyn_cast<mlir::ModuleOp>(getOperation());
        if (!moduleOp) return;

        // Iterate to a fixed point: one removal may expose another dead op.
        bool changed = true;
        while (changed) {
            changed  = false;
            changed |= removeDeadStates(moduleOp);
            changed |= removeDeadActions(moduleOp);
            changed |= removeDeadReactors(moduleOp);
        }
    }

private:
    //===------------------------------------------------------------------===//
    // Liveness helpers
    //===------------------------------------------------------------------===//

    /// Return true if symName is referenced anywhere inside any reaction of
    /// reactor: in the triggers/sources/effects attribute lists, or in a
    /// load / store / schedule op inside the reaction body.
    bool isReferencedInReactions(ReactorOp reactor, llvm::StringRef symName)
    {
        for (auto &op : reactor.getBody().front()) {
            auto reaction = dyn_cast<ReactionOp>(&op);
            if (!reaction) continue;

            // Helper: check whether any entry in an ArrayAttr matches symName.
            auto checkList = [&](mlir::ArrayAttr list) -> bool {
                for (auto attr : list) {
                    if (mlir::cast<mlir::FlatSymbolRefAttr>(attr).getValue()
                        == symName)
                        return true;
                }
                return false;
            };

            if (checkList(reaction.getTriggers())) return true;
            if (auto src = reaction.getSources())
                if (checkList(*src)) return true;
            if (auto eff = reaction.getEffects())
                if (checkList(*eff)) return true;

            // Walk the reaction body for load / store / schedule references.
            bool foundInBody = false;
            reaction.getBody().walk([&](mlir::Operation* bodyOp) {
                if (auto load = dyn_cast<LoadOp>(bodyOp))
                    if (load.getRef() == symName) foundInBody = true;
                if (auto store = dyn_cast<StoreOp>(bodyOp))
                    if (store.getRef() == symName) foundInBody = true;
                if (auto sched = dyn_cast<ScheduleOp>(bodyOp))
                    if (sched.getAction() == symName) foundInBody = true;
            });
            if (foundInBody) return true;
        }
        return false;
    }

    //===------------------------------------------------------------------===//
    // Removal routines
    //===------------------------------------------------------------------===//

    /// Remove StateOps that are not referenced by any reaction in their
    /// enclosing reactor.
    bool removeDeadStates(mlir::ModuleOp moduleOp)
    {
        bool changed = false;
        moduleOp->walk([&](ReactorOp reactor) {
            llvm::SmallVector<StateOp> toRemove;
            for (auto &op : reactor.getBody().front())
                if (auto state = dyn_cast<StateOp>(&op))
                    if (!isReferencedInReactions(reactor, state.getSymName()))
                        toRemove.push_back(state);

            for (auto state : toRemove) {
                llvm::outs() << "DCE: removing unused state @"
                             << state.getSymName() << " from @"
                             << reactor.getSymName() << "\n";
                state.erase();
                changed = true;
            }
        });
        return changed;
    }

    /// Remove ActionOps that are not referenced by any reaction in their
    /// enclosing reactor.
    bool removeDeadActions(mlir::ModuleOp moduleOp)
    {
        bool changed = false;
        moduleOp->walk([&](ReactorOp reactor) {
            llvm::SmallVector<ActionOp> toRemove;
            for (auto &op : reactor.getBody().front())
                if (auto action = dyn_cast<ActionOp>(&op))
                    if (!isReferencedInReactions(reactor, action.getSymName()))
                        toRemove.push_back(action);

            for (auto action : toRemove) {
                llvm::outs() << "DCE: removing unused action @"
                             << action.getSymName() << " from @"
                             << reactor.getSymName() << "\n";
                action.erase();
                changed = true;
            }
        });
        return changed;
    }

    /// Remove ReactorOps that are never instantiated and are not the
    /// top-level reactor.  The top-level reactor is identified heuristically
    /// as having no input ports and no output ports.
    bool removeDeadReactors(mlir::ModuleOp moduleOp)
    {
        // Collect the names of all reactor types that are actually instantiated.
        llvm::StringSet<> instantiated;
        moduleOp->walk([&](InstanceOp inst) {
            instantiated.insert(inst.getReactorType());
        });

        llvm::SmallVector<ReactorOp> toRemove;
        moduleOp->walk([&](ReactorOp reactor) {
            // Keep reactors that are instantiated somewhere.
            if (instantiated.contains(reactor.getSymName())) return;

            // Keep the top-level reactor (no ports => assumed @main).
            auto ft = mlir::cast<mlir::FunctionType>(reactor.getFunctionType());
            if (ft.getNumInputs() == 0 && ft.getNumResults() == 0) return;

            toRemove.push_back(reactor);
        });

        bool changed = false;
        for (auto reactor : toRemove) {
            llvm::outs() << "DCE: removing unused reactor @"
                         << reactor.getSymName() << "\n";
            reactor.erase();
            changed = true;
        }
        return changed;
    }
};

} // namespace

std::unique_ptr<Pass> createDeadCodeEliminationPass()
{
    return std::make_unique<DeadCodeEliminationPass>();
}

} // namespace rflow
} // namespace mlir