//===- DumpReactors.cpp - Dump reactor information ------------------------===//
//
// This file implements the RflowDumpReactorsPass, which traverses the IR and
// prints a human-readable summary of every ReactorOp in the module.
//
// For each reactor the pass prints:
//   - The reactor name and its function-type signature
//   - All block arguments (inputs and outputs)
//   - All child ops: inputs, outputs, states, timers, actions, instances,
//     reactions (with triggers/sources/effects), and connections
//
// This pass is intended for debugging and inspection only; it does not
// modify the IR.
//
//===----------------------------------------------------------------------===//

#include "reactorflow-mlir/Dialect/rflow/Transforms/Passes.h"

#include "mlir/IR/BuiltinOps.h"
#include "mlir/Pass/Pass.h"
#include "reactorflow-mlir/Dialect/rflow/Enums.h"
#include "reactorflow-mlir/Dialect/rflow/IR/Ops.h"

#include "llvm/Support/raw_ostream.h"

namespace mlir {
namespace rflow {

#define GEN_PASS_DEF_RFLOWDUMPREACTORSPASS
#include "reactorflow-mlir/Dialect/rflow/Transforms/Passes.h.inc"

namespace {

class DumpReactorsPass
        : public impl::RflowDumpReactorsPassBase<DumpReactorsPass> {
public:
    void runOnOperation() override
    {
        auto moduleOp = getOperation();

        llvm::outs() << "=== LF Reactor Dump ===\n\n";

        // Walk every ReactorOp in the module (including nested ones).
        moduleOp->walk([](ReactorOp reactor) { printReactor(reactor); });

        llvm::outs() << "=== End of Dump ===\n";
    }

private:
    /// Print a single reactor's full information to stdout.
    static void printReactor(ReactorOp reactor)
    {
        auto funcType    = mlir::cast<mlir::FunctionType>(reactor.getFunctionType());
        auto inputTypes  = funcType.getInputs();
        auto outputTypes = funcType.getResults();

        // Header line: "Reactor: @Name(i32, ...) -> (i32, ...)"
        llvm::outs() << "Reactor: @" << reactor.getSymName() << "(";
        for (unsigned i = 0; i < inputTypes.size(); ++i) {
            if (i > 0) llvm::outs() << ", ";
            llvm::outs() << inputTypes[i];
        }
        llvm::outs() << ") -> (";
        for (unsigned i = 0; i < outputTypes.size(); ++i) {
            if (i > 0) llvm::outs() << ", ";
            llvm::outs() << outputTypes[i];
        }
        llvm::outs() << ")\n";

        // Print block arguments annotated with their roles (input vs output).
        auto args      = reactor.getBody().getArguments();
        unsigned numIn = funcType.getNumInputs();
        if (!args.empty()) {
            llvm::outs() << "  Block arguments:\n";
            for (unsigned i = 0; i < args.size(); ++i) {
                llvm::outs() << "    %" << i << ": " << args[i].getType();
                llvm::outs() << (i < numIn ? " (input)" : " (output)");
                llvm::outs() << "\n";
            }
        }

        // Iterate over the reactor body and print each child op.
        for (auto &op : reactor.getBody().front())
            printChildOp(op);

        llvm::outs() << "\n";
    }

    /// Dispatch-print a single op found inside a reactor body.
    static void printChildOp(mlir::Operation &op)
    {
        if (auto input = dyn_cast<InputOp>(&op)) {
            llvm::outs() << "  Input:  @" << input.getSymName()
                         << " : " << input.getType() << "\n";

        } else if (auto output = dyn_cast<OutputOp>(&op)) {
            llvm::outs() << "  Output: @" << output.getSymName()
                         << " : " << output.getType() << "\n";

        } else if (auto state = dyn_cast<StateOp>(&op)) {
            llvm::outs() << "  State:  @" << state.getSymName()
                         << " : " << state.getType();
            if (auto init = state.getInit())
                llvm::outs() << " = " << init;
            llvm::outs() << "\n";

        } else if (auto trigger = dyn_cast<TriggerOp>(&op)) {
            llvm::outs() << "  Trigger: @" << trigger.getSymName()
                        << " " << trigger.getKind();
            if (trigger.getKind() == TriggerKind::timer) {
                llvm::outs() << "(";
                llvm::outs() << trigger.getOffset().value_or(0);
                if (trigger.getOffsetUnit().value_or(TimeUnit::Nanosecond) != TimeUnit::Nanosecond)
                    llvm::outs() << " " << trigger.getOffsetUnit();
                llvm::outs() << ", " << trigger.getPeriod().value_or(0);
                if (trigger.getPeriodUnit().value_or(TimeUnit::Nanosecond) != TimeUnit::Nanosecond)
                    llvm::outs() << " " << trigger.getPeriodUnit();
                llvm::outs() << ")";
            }
            llvm::outs() << "\n";

        } else if (auto action = dyn_cast<ActionOp>(&op)) {
            llvm::outs() << "  Action: @" << action.getSymName()
                         << " " << action.getKind();
            if (auto type = action.getType())
                llvm::outs() << " : " << *type;
            llvm::outs() << "\n";

        } else if (auto instance = dyn_cast<InstanceOp>(&op)) {
            llvm::outs() << "  Instance: @" << instance.getSymName()
                         << " of @" << instance.getReactorType() << "\n";

        } else if (auto reaction = dyn_cast<ReactionOp>(&op)) {
            printReaction(reaction);

        } else if (auto conn = dyn_cast<ConnectionOp>(&op)) {
            llvm::outs() << "  Connection: " << conn.getSource()
                         << " -> " << conn.getDestination() << "\n";
        }
    }

    /// Print a reaction with its trigger, source, and effect attribute lists.
    static void printReaction(ReactionOp reaction)
    {
        llvm::outs() << "  Reaction:\n";

        // Triggers are mandatory (enforced by ReactionOp::verify()).
        llvm::outs() << "    triggers: [";
        auto triggers = reaction.getTriggers();
        for (unsigned i = 0; i < triggers.size(); ++i) {
            if (i > 0) llvm::outs() << ", ";
            llvm::outs() << triggers[i];
        }
        llvm::outs() << "]\n";

        // Sources and effects are optional attributes.
        if (auto sources = reaction.getSources()) {
            llvm::outs() << "    sources: [";
            for (unsigned i = 0; i < sources->size(); ++i) {
                if (i > 0) llvm::outs() << ", ";
                llvm::outs() << (*sources)[i];
            }
            llvm::outs() << "]\n";
        }

        if (auto effects = reaction.getEffects()) {
            llvm::outs() << "    effects: [";
            for (unsigned i = 0; i < effects->size(); ++i) {
                if (i > 0) llvm::outs() << ", ";
                llvm::outs() << (*effects)[i];
            }
            llvm::outs() << "]\n";
        }
    }
};

} // namespace

std::unique_ptr<Pass> createDumpReactorsPass()
{
    return std::make_unique<DumpReactorsPass>();
}

} // namespace rflow
} // namespace mlir

// Pass registration for all rflow transforms.
// Placed here after Passes.cpp was removed; must be at namespace scope.
namespace mlir {
namespace rflow {
#define GEN_PASS_REGISTRATION
#include "reactorflow-mlir/Dialect/rflow/Transforms/Passes.h.inc"
} // namespace rflow
} // namespace mlir