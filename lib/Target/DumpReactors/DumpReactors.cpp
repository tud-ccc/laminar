/// Implements the translation for dumping reactor information.
///
/// @file
/// @author     Qunchao Huang (qunchao.huang@tu-dresden.de)
#include "rflow-mlir/Target/DumpReactors/DumpReactors.h"

#include "mlir/IR/BuiltinOps.h"
#include "rflow-mlir/Dialect/RFlow/IR/RFlowOps.h"
#include "rflow-mlir/Dialect/RFlow/RFlowEnums.h"

#include "llvm/Support/raw_ostream.h"

namespace mlir {
namespace rflow {

/// @brief Prints human-readable information about a single reaction.
///        Triggers are now SSA block arguments, printed by type.
/// @param reaction The reaction operation to print.
/// @param output   The output stream to write to.
static void printReaction(ReactionOp reaction, llvm::raw_ostream &output)
{
    output << "  Reaction: @" << reaction.getSymName() << "\n";

    auto &entryBlock = reaction.getBody().front();
    if (entryBlock.getNumArguments() > 0) {
        output << "    args: [";
        for (unsigned i = 0; i < entryBlock.getNumArguments(); ++i) {
            if (i > 0) output << ", ";
            output << entryBlock.getArgument(i).getType();
        }
        output << "]\n";
    }
}

/// @brief Prints human-readable information about a reactor and its contents.
/// @param reactor The reactor operation to print.
/// @param output The output stream to write to.
static void printReactor(ReactorOp reactor, llvm::raw_ostream &output)
{
    auto funcType = mlir::cast<mlir::FunctionType>(reactor.getFunctionType());
    auto inputTypes = funcType.getInputs();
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

    auto args = reactor.getBody().getArguments();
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
            output << "  State: " << state.getStateType();
            if (auto init = state.getInit()) output << " = " << init;
            output << "\n";
        } else if (auto timer = dyn_cast<TimerOp>(&op)) {
            output << "  Timer: (" << timer.getOffset()
                << ", " << timer.getPeriod() << ")\n";
        } else if (dyn_cast<StartupOp>(&op)) {
            output << "  Startup\n";
        } else if (dyn_cast<ShutdownOp>(&op)) {
            output << "  Shutdown\n";
        } else if (auto action = dyn_cast<ActionOp>(&op)) {
            output << "  Action: " << action.getKind();
            if (auto type = action.getPayloadType()) output << " : " << *type;
            output << "\n";
        } else if (auto inst = dyn_cast<InstanceOp>(&op))
            output << "  Instance: @" << inst.getSymName() << " of @"
                   << inst.getReactorType() << "\n";
        else if (auto reaction = dyn_cast<ReactionOp>(&op))
            printReaction(reaction, output);
        else if (auto conn = dyn_cast<ConnectOp>(&op))
            output << "  Connect: @" << conn.getSourceInstance()
                << "." << conn.getSourcePort()
                << " -> @" << conn.getDestInstance()
                << "." << conn.getDestPort() << "\n";
    }
    output << "\n";
}

/// @brief Dumps all reactors in the given module to the output stream.
/// @param op The top-level operation (expected to be a ModuleOp).
/// @param output The output stream to write to.
/// @return Success if op is a ModuleOp, failure otherwise.
mlir::LogicalResult dumpReactors(mlir::Operation* op, llvm::raw_ostream &output)
{
    auto moduleOp = dyn_cast<mlir::ModuleOp>(op);
    if (!moduleOp) return mlir::failure();

    output << "=== LF Reactor Dump ===\n\n";
    moduleOp->walk([&](ReactorOp reactor) { printReactor(reactor, output); });
    output << "=== End of Dump ===\n";
    return mlir::success();
}

} // namespace rflow
} // namespace mlir