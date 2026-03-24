/// Implements the translation for dumping reactor information.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)
#include "reactorflow-mlir/Target/DumpReactors/DumpReactors.h"
#include "reactorflow-mlir/Dialect/rflow/Enums.h"
#include "reactorflow-mlir/Dialect/rflow/IR/Ops.h"
#include "mlir/IR/BuiltinOps.h"
#include "llvm/Support/raw_ostream.h"

namespace mlir {
namespace rflow {

static void printReaction(ReactionOp reaction, llvm::raw_ostream &output)
{
    output << "  Reaction:\n";
    output << "    triggers: [";
    auto triggers = reaction.getTriggers();
    for (unsigned i = 0; i < triggers.size(); ++i) {
        if (i > 0) output << ", ";
        output << triggers[i];
    }
    output << "]\n";

    if (auto sources = reaction.getSources()) {
        output << "    sources: [";
        for (unsigned i = 0; i < sources->size(); ++i) {
            if (i > 0) output << ", ";
            output << (*sources)[i];
        }
        output << "]\n";
    }

    if (auto effects = reaction.getEffects()) {
        output << "    effects: [";
        for (unsigned i = 0; i < effects->size(); ++i) {
            if (i > 0) output << ", ";
            output << (*effects)[i];
        }
        output << "]\n";
    }
}

static void printReactor(ReactorOp reactor, llvm::raw_ostream &output)
{
    auto funcType    = mlir::cast<mlir::FunctionType>(reactor.getFunctionType());
    auto inputTypes  = funcType.getInputs();
    auto outputTypes = funcType.getResults();

    output << "Reactor: @" << reactor.getSymName() << "(";
    for (unsigned i = 0; i < inputTypes.size(); ++i) {
        if (i > 0) output << ", ";
        output << inputTypes[i];
    }
    output << ") -> (";
    for (unsigned i = 0; i < outputTypes.size(); ++i) {
        if (i > 0) output << ", ";
        output << outputTypes[i];
    }
    output << ")\n";

    auto args      = reactor.getBody().getArguments();
    unsigned numIn = funcType.getNumInputs();
    if (!args.empty()) {
        output << "  Block arguments:\n";
        for (unsigned i = 0; i < args.size(); ++i) {
            output << "    %" << i << ": " << args[i].getType();
            output << (i < numIn ? " (input)" : " (output)");
            output << "\n";
        }
    }

    for (auto &op : reactor.getBody().front()) {
        if (auto state = dyn_cast<StateOp>(&op)) {
            output << "  State:  @" << state.getSymName()
                << " : " << state.getType();
            if (auto init = state.getInit()) output << " = " << init;
            output << "\n";
        } else if (auto trigger = dyn_cast<TriggerOp>(&op)) {
            output << "  Trigger: @" << trigger.getSymName()
                << " " << trigger.getKind();
            if (trigger.getKind() == TriggerKind::timer) {
                output << "(" << trigger.getOffset().value_or(0);
                output << ", " << trigger.getPeriod().value_or(0) << ")";
            }
            output << "\n";
        } else if (auto action = dyn_cast<ActionOp>(&op)) {
            output << "  Action: @" << action.getSymName()
                << " " << action.getKind();
            if (auto type = action.getType()) output << " : " << *type;
            output << "\n";
        } else if (auto inst = dyn_cast<InstanceOp>(&op))
            output << "  Instance: @" << inst.getSymName()
                << " of @" << inst.getReactorType() << "\n";
        else if (auto reaction = dyn_cast<ReactionOp>(&op))
            printReaction(reaction, output);
        else if (auto conn = dyn_cast<ConnectionOp>(&op))
            output << "  Connection: " << conn.getSource()
                << " -> " << conn.getDestination() << "\n";
    }
    output << "\n";
}

mlir::LogicalResult dumpReactors(mlir::Operation *op,
                                 llvm::raw_ostream &output)
{
    auto moduleOp = dyn_cast<mlir::ModuleOp>(op);
    if (!moduleOp) return mlir::failure();

    output << "=== LF Reactor Dump ===\n\n";
    moduleOp->walk([&](ReactorOp reactor) {
        printReactor(reactor, output);
    });
    output << "=== End of Dump ===\n";
    return mlir::success();
}

} // namespace rflow
} // namespace mlir